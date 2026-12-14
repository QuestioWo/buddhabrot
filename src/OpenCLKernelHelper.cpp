//===========================================================================//
///
/// Copyright Jim Carty © 2020
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#include "OpenCLKernelHelper.hpp"

#include "CellGeometry.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <vector>

#ifdef _WIN32
    #include <io.h>
    #define PROGRESS_ISATTY(fd) _isatty(fd)
    #define PROGRESS_FILENO(f) _fileno(f)
#else
    #include <unistd.h>
    #define PROGRESS_ISATTY(fd) isatty(fd)
    #define PROGRESS_FILENO(f) fileno(f)
#endif

#ifdef _WIN32
    #include <windows.h>
#elif defined(__APPLE__)
    #include <mach-o/dyld.h>
#else
    #include <unistd.h>
#endif

static const char *KERNEL_FUNCTION_NAME = "escape";
static const char *KERNEL_BASENAME = "EscapeKernel.cl";

static unsigned int** g_cellsGPU;
static unsigned int* g_maxCount;
static std::pair<Real, Real> MIN_GPU;
static Real cellRealWidth;

// The view as the caller gave it, before rounding to Real. Samples are placed
// from these, so that mirror image samples are rounded from exact mirror
// image values.
static double viewMinReal, viewMinImag, viewCellWidth;
static unsigned long int count;
static unsigned int cellsPerRow;

// What the kernel iterates. Prepended to the kernel source as #defines rather
// than passed as -D options, because a formula is arbitrary text -- spaces,
// commas, parentheses -- and implementations disagree on how -D values are
// quoted and split.
static std::string fractalPrelude;
static bool juliaMode = false;

void setFractal(const std::string& formula, bool julia, double juliaReal, double juliaImag, double bailout) {
    char line[256];
    fractalPrelude.clear();

    if (!formula.empty())
        fractalPrelude += "#define FORMULA (" + formula + ")\n";

    juliaMode = julia;
    if (julia) {
        snprintf(line, sizeof(line), "#define JULIA 1\n#define JULIA_R (%.17g)\n#define JULIA_I (%.17g)\n", juliaReal, juliaImag);
        fractalPrelude += line;
    }

    snprintf(line, sizeof(line), "#define BAILOUT2 (%.17g)\n", bailout * bailout);
    fractalPrelude += line;

    // Puts compiler messages back onto the kernel's own line numbers.
    fractalPrelude += "#line 1\n";
}

// -k: an orbit counts only if it took at least this many iterations to
// escape. 0, the default, counts every escaping orbit.
static unsigned int minEscapeIterations = 0;

void setMinEscapeIterations(unsigned int k) {
    minEscapeIterations = k;
}

// Cuts total iterations into launches of at most groupMax, with a launch
// boundary falling exactly at split if split is inside (0, total).
static std::vector<unsigned int> groupSchedule(unsigned int total, unsigned int groupMax, unsigned int split, size_t* groupsBeforeSplit) {
    std::vector<unsigned int> out;
    unsigned int done = 0;
    *groupsBeforeSplit = 0;

    if (groupMax == 0)
        groupMax = total;

    while (done < total) {
        unsigned int length = total - done < groupMax ? total - done : groupMax;

        if (split > done && split < done + length)
            length = split - done;

        out.push_back(length);
        done += length;

        if (done == split)
            *groupsBeforeSplit = out.size();
    }

    return out;
}

// Side of the stratified sub-cell grid: each cell is sampled side * side times.
static unsigned int samplesSide = 1;

void setSamplesPerCellSide(unsigned int side) {
    samplesSide = side < 1 ? 1 : side;
}


static bool fileReadable(const std::string& path) {
    if (path.empty())
        return false;

    FILE* file = fopen(path.c_str(), "rb");
    if (file == NULL)
        return false;

    fclose(file);
    return true;
}

// Absolute path of the running executable, or an empty string if it cannot be
// determined on this platform.
static std::string executableDirectory() {
    std::string path;

#ifdef _WIN32
    char buffer[MAX_PATH];
    const DWORD written = GetModuleFileNameA(NULL, buffer, MAX_PATH);
    if (written > 0 && written < MAX_PATH)
        path.assign(buffer, written);
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(NULL, &size);
    std::vector<char> buffer(size + 1, '\0');
    if (size > 0 && _NSGetExecutablePath(buffer.data(), &size) == 0)
        path.assign(buffer.data());
#else
    std::vector<char> buffer(4096, '\0');
    const ssize_t written = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
    if (written > 0)
        path.assign(buffer.data(), (size_t)written);
#endif

    if (path.empty())
        return path;

    const size_t separator = path.find_last_of("/\\");
    if (separator == std::string::npos)
        return std::string();

    return path.substr(0, separator);
}

std::string findKernelFile() {
    std::vector<std::string> candidates;

    // An explicit override always wins, which also gives packagers somewhere
    // to point at an installed copy of the kernel.
    const char* fromEnvironment = getenv("BUDDHABROT_KERNEL");
    if (fromEnvironment != NULL)
        candidates.push_back(std::string(fromEnvironment));

    // Historic behaviour: relative to the working directory, which required
    // the program to be launched from the root of the repository.
    candidates.push_back(std::string("src/") + KERNEL_BASENAME);

    const std::string exeDirectory = executableDirectory();
    if (!exeDirectory.empty()) {
        candidates.push_back(exeDirectory + "/" + KERNEL_BASENAME);
        candidates.push_back(exeDirectory + "/src/" + KERNEL_BASENAME);
        candidates.push_back(exeDirectory + "/../src/" + KERNEL_BASENAME);
    }

    for (size_t i = 0; i < candidates.size(); ++i) {
        if (fileReadable(candidates[i]))
            return candidates[i];
    }

    return std::string();
}

// Every device of every platform, in the order -g numbers them.
struct DeviceEntry {
    cl_platform_id platform;
    cl_device_id device;
    std::string name;
    std::string platformName;
    cl_device_type type;
    bool unified;
    cl_ulong memory;
};

static int requestedDevice = -1;

void setDeviceIndex(int index) {
    requestedDevice = index;
}

static std::vector<DeviceEntry> enumerateDevices() {
    std::vector<DeviceEntry> out;
    cl_uint platformCount = 0;

    if (clGetPlatformIDs(0, NULL, &platformCount) != CL_SUCCESS || platformCount == 0)
        return out;

    std::vector<cl_platform_id> platforms(platformCount);
    clGetPlatformIDs(platformCount, platforms.data(), NULL);

    for (cl_platform_id platform : platforms) {
        char platformName[256] = { '\0' };
        clGetPlatformInfo(platform, CL_PLATFORM_NAME, sizeof(platformName) - 1, platformName, NULL);

        cl_uint deviceCount = 0;
        if (clGetDeviceIDs(platform, CL_DEVICE_TYPE_ALL, 0, NULL, &deviceCount) != CL_SUCCESS || deviceCount == 0)
            continue;

        std::vector<cl_device_id> devices(deviceCount);
        clGetDeviceIDs(platform, CL_DEVICE_TYPE_ALL, deviceCount, devices.data(), NULL);

        for (cl_device_id device : devices) {
            DeviceEntry e;
            char name[256] = { '\0' };
            cl_bool unified = CL_FALSE;

            e.platform = platform;
            e.device = device;
            e.type = 0;
            e.memory = 0;
            clGetDeviceInfo(device, CL_DEVICE_NAME, sizeof(name) - 1, name, NULL);
            clGetDeviceInfo(device, CL_DEVICE_TYPE, sizeof(e.type), &e.type, NULL);
            clGetDeviceInfo(device, CL_DEVICE_HOST_UNIFIED_MEMORY, sizeof(unified), &unified, NULL);
            clGetDeviceInfo(device, CL_DEVICE_GLOBAL_MEM_SIZE, sizeof(e.memory), &e.memory, NULL);
            e.name = name;
            e.platformName = platformName;
            e.unified = unified == CL_TRUE;
            out.push_back(e);
        }
    }

    return out;
}

static const char* deviceKind(const DeviceEntry& e) {
    if (e.type & CL_DEVICE_TYPE_GPU)
        return e.unified ? "integrated GPU" : "GPU";
    if (e.type & CL_DEVICE_TYPE_CPU)
        return "CPU";
    if (e.type & CL_DEVICE_TYPE_ACCELERATOR)
        return "accelerator";
    return "other";
}

// Higher is preferred: a discrete GPU, then an integrated one, then the CPU.
// Within a kind the larger memory wins, since memory is what bounds -w.
static int deviceRank(const DeviceEntry& e) {
    if (e.type & CL_DEVICE_TYPE_GPU)
        return e.unified ? 3 : 4;
    if (e.type & CL_DEVICE_TYPE_ACCELERATOR)
        return 2;
    if (e.type & CL_DEVICE_TYPE_CPU)
        return 1;
    return 0;
}

int listDevices() {
    const std::vector<DeviceEntry> devices = enumerateDevices();

    if (devices.empty()) {
        std::cout << "No OpenCL devices found" << std::endl;
        return 1;
    }

    for (size_t i = 0; i < devices.size(); ++i)
        std::cout << '\t' << i << ": " << devices[i].name << " (" << deviceKind(devices[i]) << ", "
                  << (devices[i].memory >> 20) << " MiB) on " << devices[i].platformName << std::endl;

    return 0;
}

// The device -g asked for, or else the best ranked one. This used to take
// the first GPU of the first platform and give up if it had none, which on a
// machine with an integrated and a discrete GPU depended on the order the
// drivers happened to register in, and refused outright to use a CPU device.
// Now that the iteration is OpenCL only, an OpenCL CPU runtime (PoCL, or
// Intel's) is how a machine without a usable GPU renders.
static bool chooseDevice(cl_platform_id* platform, cl_device_id* device) {
    const std::vector<DeviceEntry> devices = enumerateDevices();

    if (devices.empty())
        return false;

    size_t pick = 0;

    if (requestedDevice >= 0) {
        if ((size_t)requestedDevice >= devices.size()) {
            std::cout << "There is no OpenCL device " << requestedDevice << "; these are available:" << std::endl;
            listDevices();
            exit(1);
        }

        pick = (size_t)requestedDevice;
    } else {
        for (size_t i = 1; i < devices.size(); ++i) {
            const int a = deviceRank(devices[i]), b = deviceRank(devices[pick]);
            if (a > b || (a == b && devices[i].memory > devices[pick].memory))
                pick = i;
        }
    }

    *platform = devices[pick].platform;
    *device = devices[pick].device;
    return true;
}

// One line of progress over every kernel launch of the render: all sample
// passes, all batches, both passes' iteration groups. On a terminal it is
// redrawn in place; written to a file or a pipe it would leave thousands of
// carriage returns behind, so there it prints a plain line every 5%.
//
// The estimate assumes the launches still to come cost what the ones so far
// did. The two passes are not equal -- the counting pass runs only the
// escaping points but does the atomics -- and they alternate, so the estimate
// settles after the first batch or two.
class Progress {
public:
    explicit Progress(unsigned long long total)
        : m_total(total ? total : 1), m_done(0), m_lastPercent(-1),
          m_tty(PROGRESS_ISATTY(PROGRESS_FILENO(stdout)) != 0),
          m_start(std::chrono::steady_clock::now()), m_lastDraw(m_start - std::chrono::seconds(1)) {
        draw(true);
    }

    void step() {
        ++m_done;
        draw(m_done >= m_total);
    }

    void finish() {
        // step() has already drawn the final state if it reached the total.
        if (m_done < m_total || m_tty) {
            m_done = m_total;
            draw(true);
        }
        if (m_tty)
            std::cout << std::endl;
    }

private:
    static std::string clock(double seconds) {
        char out[32];
        const unsigned long s = (unsigned long)(seconds + 0.5);

        if (s >= 3600)
            snprintf(out, sizeof(out), "%luh%02lum%02lus", s / 3600, (s / 60) % 60, s % 60);
        else if (s >= 60)
            snprintf(out, sizeof(out), "%lum%02lus", s / 60, s % 60);
        else
            snprintf(out, sizeof(out), "%lus", s);

        return out;
    }

    void draw(bool force) {
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        const double fraction = (double)m_done / (double)m_total;
        const int percent = (int)(fraction * 100.0);

        if (m_tty) {
            if (!force && now - m_lastDraw < std::chrono::milliseconds(200))
                return;
        } else if (!force && percent / 5 == m_lastPercent / 5) {
            return;
        }

        m_lastDraw = now;
        m_lastPercent = percent;

        const double elapsed = std::chrono::duration<double>(now - m_start).count();
        const std::string eta = m_done > 0 && m_done < m_total
                              ? clock(elapsed / fraction - elapsed) : std::string("--");

        const int width = 30;
        const int filled = (int)(fraction * width);
        std::string bar(filled, '#');
        bar.append(width - filled, '.');

        char line[160];
        snprintf(line, sizeof(line), "[%s] %5.1f%%  elapsed %s  eta %s",
                 bar.c_str(), fraction * 100.0, clock(elapsed).c_str(), eta.c_str());

        if (m_tty)
            std::cout << '\r' << line << "   " << std::flush;
        else
            std::cout << line << std::endl;
    }

    unsigned long long m_total;
    unsigned long long m_done;
    int m_lastPercent;
    bool m_tty;
    std::chrono::steady_clock::time_point m_start;
    std::chrono::steady_clock::time_point m_lastDraw;
};

static void reportBuildFailure(cl_program program, cl_device_id deviceId, cl_int err) {
    std::cout << "Failed to build program executable (error " << err
              << "). Check the OpenCL install" << std::endl;

    if (fractalPrelude.find("#define FORMULA") != std::string::npos)
        std::cout << "A -f formula is compiled into the kernel, so an error in it shows up here. It must be an"
                     " OpenCL C expression in z and c; see -h for the helpers available" << std::endl;

    size_t length = 0;
    if (clGetProgramBuildInfo(program, deviceId, CL_PROGRAM_BUILD_LOG, 0, NULL, &length) == CL_SUCCESS && length > 0) {
        std::vector<char> buffer(length + 1, '\0');
        if (clGetProgramBuildInfo(program, deviceId, CL_PROGRAM_BUILD_LOG, length, buffer.data(), NULL) == CL_SUCCESS)
            std::cout << buffer.data() << std::endl;
    }
}

// Chooses how many starting points to run at once.
//
// The counting pass writes into the whole image, because a trajectory started
// anywhere may visit any cell, so that one buffer cannot be split and sets a
// floor on what the device has to hold. Every other buffer is per starting
// point, so the starting points are processed in batches sized to whatever
// memory is left. The resolution is therefore no longer capped by the device:
// a wider image costs more only in the image sized buffers, and the batch
// simply becomes smaller.
// How many allocations the counts buffer is spread over, and how many whole
// image rows each one holds. Both are decided from what the device reports,
// and both are passed to the kernel as -D so that the arity of its parameter
// list matches.
// The kernel writes out BANK_PARAMS chains up to this arity. Sixteen banks of
// even a modest per-allocation cap is far more memory than any current device
// has, so this is a formality rather than a real limit.
#define MAX_BANKS 16

static unsigned int banksUsed = 1;
static unsigned long int rowsPerBank = 0;

// The counting pass accumulates with atomic_inc, so its buffer wants to live
// on the device for the whole render and be read back once at the end.
//
// It used to be created, zeroed from the host, read back and added into the
// host's totals on every single call -- that is once per iteration group per
// batch. At -w 48973 and -i 10000 that is 45 batches x 141 groups = 6345
// round trips of an 8.93 GiB buffer: about 111 TiB over PCIe, plus 1.5e13
// host side additions, none of which does any arithmetic the device had not
// already done. It was also why GPU memory use rose and collapsed in sawtooth
// fashion rather than sitting flat.
static cl_mem countBuffers[MAX_BANKS];
static size_t countElements[MAX_BANKS];
static size_t countOffsets[MAX_BANKS];
static bool countBuffersReady = false;

// Lays out the persistent counting buffers and zeroes them on the device.
static void createCountBuffers(cl_context context, cl_command_queue commands, unsigned long int totalCells) {
    const cl_uint zero = 0;
    cl_int err = CL_SUCCESS;

    for (unsigned int b = 0; b < banksUsed; ++b) {
        size_t offset;
        size_t elements;

        if (banksUsed == 1) {
            offset = 0;
            elements = (size_t)totalCells;
        } else {
            const unsigned long int firstRow = (unsigned long int)b * rowsPerBank;
            unsigned long int rows = rowsPerBank;

            if (firstRow + rows > cellsPerRow)
                rows = cellsPerRow - firstRow;

            offset = (size_t)firstRow * cellsPerRow;
            elements = (size_t)rows * cellsPerRow;
        }

        countOffsets[b] = offset;
        countElements[b] = elements;
        countBuffers[b] = clCreateBuffer(context, CL_MEM_READ_WRITE, sizeof(cl_uint) * elements, NULL, &err);

        if (!countBuffers[b] || err != CL_SUCCESS) {
            std::cout << "Failed to allocate the counts buffer (error " << err << "). Use a lower -w" << std::endl;
            exit(1);
        }

        // A fresh buffer's contents are undefined and the kernel only ever
        // increments, so this has to happen -- but once, not per group.
        err = clEnqueueFillBuffer(commands, countBuffers[b], &zero, sizeof(zero), 0, sizeof(cl_uint) * elements, 0, NULL, NULL);

        if (err != CL_SUCCESS) {
            std::cout << "Failed to clear the counts buffer (error " << err << ")" << std::endl;
            exit(1);
        }
    }

    clFinish(commands);
    countBuffersReady = true;
}

static void readCountBuffers(cl_command_queue commands, cl_uint* into) {
    for (unsigned int b = 0; b < banksUsed; ++b) {
        const cl_int err = clEnqueueReadBuffer(commands, countBuffers[b], CL_TRUE, 0,
                                               sizeof(cl_uint) * countElements[b],
                                               into + countOffsets[b], 0, NULL, NULL);

        if (err != CL_SUCCESS) {
            std::cout << "Failed to read back the counts buffer (error " << err << ")" << std::endl;
            exit(1);
        }
    }
}

static void releaseCountBuffers() {
    if (!countBuffersReady)
        return;

    for (unsigned int b = 0; b < banksUsed; ++b)
        clReleaseMemObject(countBuffers[b]);

    countBuffersReady = false;
}

// Splits the counts buffer across as few allocations as the device's
// per-allocation cap allows. Banks hold whole rows, so no single write ever
// straddles two of them and each bank reads back into one contiguous span of
// the host's image.
static void planBanks(cl_device_id deviceId, unsigned long int width) {
    cl_ulong maxAlloc = 0;
    clGetDeviceInfo(deviceId, CL_DEVICE_MAX_MEM_ALLOC_SIZE, sizeof(maxAlloc), &maxAlloc, NULL);

    const cl_ulong rowBytes = (cl_ulong)width * sizeof(cl_uint);

    if (maxAlloc == 0 || rowBytes == 0 || (cl_ulong)width * rowBytes <= maxAlloc) {
        banksUsed = 1;
        rowsPerBank = width;
        return;
    }

    cl_ulong rows = maxAlloc / rowBytes;

    if (rows == 0) {
        std::cout << "A single row of " << width << " cells needs " << (rowBytes >> 20)
                  << " MiB, which is more than this device will allocate at once ("
                  << (maxAlloc >> 20) << " MiB). Use a smaller -w." << std::endl;
        exit(1);
    }

    unsigned long int banks = (unsigned long int)((width + rows - 1) / rows);

    if (banks > MAX_BANKS) {
        // Spread the rows evenly over the banks that are available rather than
        // filling each to the cap, so the arity stays within what the kernel
        // was written for whenever the memory genuinely fits.
        rows = (width + MAX_BANKS - 1) / MAX_BANKS;
        banks = (unsigned long int)((width + rows - 1) / rows);

        if (rows * rowBytes > maxAlloc) {
            std::cout << "A " << width << " x " << width << " fractal needs its counts split over more"
                      << std::endl;
            std::cout << "than " << MAX_BANKS << " allocations on this device, which the kernel does not"
                      << std::endl;
            std::cout << "support. Use a smaller -w." << std::endl;
            exit(1);
        }
    }

    banksUsed = (unsigned int)banks;
    rowsPerBank = (unsigned long int)rows;

    std::cout << "Counts split over " << banksUsed << " allocations of " << rowsPerBank
              << " rows (" << ((rowsPerBank * width * sizeof(cl_uint)) >> 20)
              << " MiB each); this device caps one allocation at " << (maxAlloc >> 20)
              << " MiB" << std::endl;
}

static unsigned long int chooseBatchSize(cl_device_id deviceId, unsigned long int totalCells) {
    const char* requested = getenv("BUDDHABROT_BATCH");
    if (requested != NULL && atol(requested) > 0) {
        const unsigned long int asked = (unsigned long int)atol(requested);
        return asked < totalCells ? asked : totalCells;
    }

    cl_ulong globalMem = 0;
    cl_ulong maxAlloc = 0;
    clGetDeviceInfo(deviceId, CL_DEVICE_GLOBAL_MEM_SIZE, sizeof(globalMem), &globalMem, NULL);
    clGetDeviceInfo(deviceId, CL_DEVICE_MAX_MEM_ALLOC_SIZE, sizeof(maxAlloc), &maxAlloc, NULL);

    if (globalMem == 0)
        return totalCells;

    // Leaving headroom for the display, the driver and the runtime's own
    // staging copies: asking for all of it fails on a card that is also
    // driving a monitor. The counts are allowed the larger share because they
    // are what sets the resolution; the batch simply shrinks to fit around
    // them, and a small batch costs time rather than correctness.
    const cl_ulong budget = (cl_ulong)((double)globalMem * 0.85);
    const cl_ulong countsCeiling = (cl_ulong)((double)globalMem * 0.75);
    const cl_ulong imageBuffer = (cl_ulong)totalCells * sizeof(cl_uint);

    // Banking (planBanks, called before the programs are built) has already
    // removed the per-allocation cap as a limit on -w. What is left is the
    // device total: the counts have to coexist with the batch buffers and
    // with whatever the driver and the display need.
    if (imageBuffer > countsCeiling) {
        const unsigned long int widest = (unsigned long int)sqrt((double)countsCeiling / sizeof(cl_uint));

        std::cout << "The counts for a " << cellsPerRow << " x " << cellsPerRow << " fractal need "
                  << (imageBuffer >> 20) << " MiB, and this device has" << std::endl;
        std::cout << (globalMem >> 20) << " MiB in total. That buffer covers the whole image, so batching" << std::endl;
        std::cout << "cannot divide it. The widest this device can do is -w " << widest << '.' << std::endl;
        exit(1);
    }

    // originalCells, currentCells and interimResults: two Reals each per point
    const cl_ulong perPoint = 6 * sizeof(Real);
    cl_ulong batch = (budget - imageBuffer) / perPoint;

    if (maxAlloc > 0 && batch * 2 * sizeof(Real) > maxAlloc)
        batch = maxAlloc / (2 * sizeof(Real));

    if (batch < 1024)
        batch = 1024;

    return batch < totalCells ? (unsigned long int)batch : totalCells;
}

// Sets the arguments and runs one launch of the escape kernel over items work
// items, waiting for it to finish: launches are long, so the wait costs
// nothing, and it keeps the progress bar honest and each launch within what
// a display driver's watchdog will allow.
static void launchEscape(cl_command_queue commands, cl_kernel kernel, cl_device_id deviceId,
                         cl_mem zState, cl_mem earlyFlags, cl_mem escapeList, cl_mem escapeCount,
                         unsigned long int firstCell, cl_uint sample, cl_uint items, cl_uint iterations,
                         bool firstGroup, bool lastGroup, bool markEarly, bool countKernel) {
    const cl_ulong firstCellArg = firstCell;
    const cl_uint firstArg = firstGroup, lastArg = lastGroup, earlyArg = markEarly;
    cl_int err = CL_SUCCESS;

    err |= clSetKernelArg(kernel, 0, sizeof(cl_mem), &zState);
    err |= clSetKernelArg(kernel, 1, sizeof(cl_mem), &earlyFlags);
    err |= clSetKernelArg(kernel, 2, sizeof(cl_mem), &escapeList);
    err |= clSetKernelArg(kernel, 3, sizeof(cl_mem), &escapeCount);
    err |= clSetKernelArg(kernel, 4, sizeof(cl_ulong), &firstCellArg);
    err |= clSetKernelArg(kernel, 5, sizeof(cl_uint), &sample);
    err |= clSetKernelArg(kernel, 6, sizeof(cl_uint), &items);
    err |= clSetKernelArg(kernel, 7, sizeof(cl_uint), &iterations);
    err |= clSetKernelArg(kernel, 8, sizeof(cl_uint), &firstArg);
    err |= clSetKernelArg(kernel, 9, sizeof(cl_uint), &lastArg);
    err |= clSetKernelArg(kernel, 10, sizeof(cl_uint), &earlyArg);
    err |= clSetKernelArg(kernel, 11, sizeof(Real), &(MIN_GPU.first));
    err |= clSetKernelArg(kernel, 12, sizeof(Real), &(MIN_GPU.second));
    err |= clSetKernelArg(kernel, 13, sizeof(Real), &cellRealWidth);

    // The bank pointers come last so every argument before them keeps a fixed
    // index whatever the arity. The check pass is built with one bank and
    // never touches it, but the argument still has to be set.
    const unsigned int bankCount = countKernel ? banksUsed : 1;
    for (unsigned int b = 0; b < bankCount; ++b)
        err |= clSetKernelArg(kernel, 14 + b, sizeof(cl_mem), &countBuffers[b]);

    if (err != CL_SUCCESS) {
        std::cout << "Failed to set kernel arguments: " << err << std::endl;
        exit(1);
    }

    size_t local = 0;
    if (clGetKernelWorkGroupInfo(kernel, deviceId, CL_KERNEL_WORK_GROUP_SIZE, sizeof(local), &local, NULL) != CL_SUCCESS || local == 0)
        local = 1;

    // No wider than the problem, and the global size rounded up to whole
    // work groups; the kernel discards the tail.
    if (local > items)
        local = items;

    const size_t global = ((size_t)items + local - 1) / local * local;

    err = clEnqueueNDRangeKernel(commands, kernel, 1, NULL, &global, &local, 0, NULL, NULL);
    if (err != CL_SUCCESS) {
        std::cout << "Failed to execute kernel (error " << err << "). Check the OpenCL install" << std::endl;
        exit(1);
    }

    clFinish(commands);
}

void calculateCells(unsigned int** cellsGPU, unsigned int* maxCount, unsigned int* iterations, unsigned int* cellsPerRowPassed, const std::pair<long double, long double>* min, long double* cellRealWidthPassed, bool* anti, unsigned int* iterationsMax) {
    printf("Using %d-bit (%s) floating point precision\n", PRECISION, PRECISION == 64 ? "double" : "float");

    g_cellsGPU = cellsGPU;
    g_maxCount = maxCount;
    cellsPerRow = *cellsPerRowPassed;

    count = (unsigned long int) cellsPerRow * cellsPerRow;

    if (*iterationsMax == 0) {
        *iterationsMax = (unsigned int)(3.28E11 * pow(cellsPerRow, -2.06));

        // The division used to be done in integer arithmetic before being
        // handed to ceil(), so the ceil() was a no-op.
        if (*anti)
            *iterationsMax = (unsigned int) ceil(*iterationsMax / 8.0);
    }

    // The group count below divides by this, and the estimate above reaches
    // zero for very large widths.
    if (*iterationsMax == 0)
        *iterationsMax = 1;

    std::cout << "Iterations per group := " << *iterationsMax << std::endl;

    // 1000-500 maximum for 6001
    // ~5500 maximum for 2001
    // >7500 maximum for 501

    cl_platform_id platformId;
    cl_device_id deviceId;
    cl_context context;
    cl_command_queue commands;
    cl_kernel kernelCheck;
    cl_kernel kernelCount;
    cl_program programCheck;
    cl_program programCount;

    cl_int err;

    // One count a cell. The cell's position in the plane is derived from its
    // index by CellGeometry.hpp rather than stored beside it, and the count is
    // an integer rather than a Real: at single precision a Real stopped being
    // able to hold a count exactly past 2^24.
    (*g_cellsGPU) = new unsigned int[count]();

    cellRealWidth = (Real)*cellRealWidthPassed;
    MIN_GPU = { (Real)min->first, (Real)min->second };
    viewMinReal = (double)min->first;
    viewMinImag = (double)min->second;
    viewCellWidth = (double)*cellRealWidthPassed;

    if (!chooseDevice(&platformId, &deviceId)) {
        std::cout << "Failed to find any OpenCL device." << std::endl;
        std::cout << "\tNo OpenCL platform is installed or none could be loaded. The ICD loader" << std::endl;
        std::cout << "\treads /etc/OpenCL/vendors/*.icd; each names a library that must both exist" << std::endl;
        std::cout << "\tand be able to reach the device. Note that under WSL the GPU is only" << std::endl;
        std::cout << "\treachable through the libraries in /usr/lib/wsl/lib, not through a Linux" << std::endl;
        std::cout << "\tnative driver package installed inside the distribution. Without a GPU," << std::endl;
        std::cout << "\tan OpenCL CPU runtime -- PoCL (pocl-opencl-icd), or Intel's -- will do." << std::endl;
        exit(1);
    }

    // Named, so that a render that comes out unexpectedly slow is
    // diagnosable rather than mysterious; -g list shows the alternatives.
    {
        char platformName[256] = { '\0' };
        char deviceName[256] = { '\0' };
        cl_ulong deviceGlobalMem = 0;
        cl_ulong deviceMaxAlloc = 0;

        clGetPlatformInfo(platformId, CL_PLATFORM_NAME, sizeof(platformName) - 1, platformName, NULL);
        clGetDeviceInfo(deviceId, CL_DEVICE_NAME, sizeof(deviceName) - 1, deviceName, NULL);
        clGetDeviceInfo(deviceId, CL_DEVICE_GLOBAL_MEM_SIZE, sizeof(deviceGlobalMem), &deviceGlobalMem, NULL);
        clGetDeviceInfo(deviceId, CL_DEVICE_MAX_MEM_ALLOC_SIZE, sizeof(deviceMaxAlloc), &deviceMaxAlloc, NULL);

        std::cout << "Using " << deviceName << " on " << platformName << std::endl;
        std::cout << "\t" << (deviceGlobalMem >> 20) << " MiB total, " << (deviceMaxAlloc >> 20)
                  << " MiB largest single allocation" << std::endl;
    }

    if (PRECISION == 64) {
        char extensions[8192] = { '\0' };
        clGetDeviceInfo(deviceId, CL_DEVICE_EXTENSIONS, sizeof(extensions) - 1, extensions, NULL);

        if (strstr(extensions, "cl_khr_fp64") == NULL && strstr(extensions, "cl_amd_fp64") == NULL) {
            std::cout << "This device supports neither cl_khr_fp64 nor cl_amd_fp64, so it cannot run" << std::endl;
            std::cout << "the double precision build. Rebuild with -DOPENCL_DOUBLE_PRECISION=OFF" << std::endl;
            exit(1);
        }
    }

    // Sample points are generated on the device in double where it can, so
    // that they come out exactly as the host used to make them.
    bool sampleDouble = PRECISION == 64;
    {
        char extensions[8192] = { '\0' };
        clGetDeviceInfo(deviceId, CL_DEVICE_EXTENSIONS, sizeof(extensions) - 1, extensions, NULL);
        if (strstr(extensions, "cl_khr_fp64") != NULL)
            sampleDouble = true;
    }

    context = clCreateContext(0, 1, &deviceId, NULL, NULL, &err);
    if (!context) {
        std::cout << "Couldn't create a compute context using GPU. Check the OpenCL install" << std::endl;
        exit(1);
    }

    commands = clCreateCommandQueue(context, deviceId, 0, &err);
    if (!commands) {
        std::cout << "Failed to create a command queue. Check the OpenCL install" << std::endl;
        exit(1);
    }

    const std::string kernelPath = findKernelFile();
    if (kernelPath.empty()) {
        std::cout << "Failed to locate " << KERNEL_BASENAME << ". Looked in $BUDDHABROT_KERNEL, ./src/ and next to the executable" << std::endl;
        exit(1);
    }

    // Must happen before either clBuildProgram: the number of banks decides
    // the kernel's parameter list, and it is passed in as -D BANKS.
    planBanks(deviceId, cellsPerRow);

    size_t length = 0;
    char* source;
    err = loadTextFromFile(kernelPath.c_str(), &source, &length);
    if (err != 0) {
        std::cout << "Failed to load kernel source from " << kernelPath << std::endl;
        exit(1);
    }

    // Two separate program objects, one per set of -D flags. The previous
    // version called clBuildProgram twice on a single program object, which
    // meant the second build silently depended on the implementation
    // discarding the first build's state.
    // The view, for the kernel to place sample points with. Written as hex
    // floating literals, which are exact, and which stay valid single
    // precision literals with an f suffix where the device has no double.
    std::string prelude;
    {
        char line[256];
        const char* suffix = sampleDouble ? "" : "f";
        snprintf(line, sizeof(line), "#define VIEW_MIN_RE (%a%s)\n#define VIEW_MIN_IM (%a%s)\n#define VIEW_CELL_W (%a%s)\n",
                 viewMinReal, suffix, viewMinImag, suffix, viewCellWidth, suffix);
        prelude = line + fractalPrelude;
    }

    const char* sources[2] = { prelude.c_str(), source };

    programCheck = clCreateProgramWithSource(context, 2, sources, NULL, &err);
    if (!programCheck || err != CL_SUCCESS) {
        std::cout << "Failed to create program from source (error " << err << "). Check the OpenCL install" << std::endl;
        exit(1);
    }

    programCount = clCreateProgramWithSource(context, 2, sources, NULL, &err);
    if (!programCount || err != CL_SUCCESS) {
        std::cout << "Failed to create program from source (error " << err << "). Check the OpenCL install" << std::endl;
        exit(1);
    }

    free(source);

    // Build the program executable for running check kernel
    char compileArgs[512];
    snprintf(compileArgs, sizeof(compileArgs), "-D CELLS_PER_ROW=%u -D ANTI=%d -D USE_DOUBLE=%d -D CHECK=true -D BANKS=1 -D ROWS_PER_BANK=%lu -D SAMPLES_SIDE=%u -D SAMPLE_DOUBLE=%d", cellsPerRow, (int)*anti, PRECISION == 64 ? 1 : 0, (unsigned long)cellsPerRow, samplesSide, sampleDouble ? 1 : 0);

    err = clBuildProgram(programCheck, 1, &deviceId, compileArgs, NULL, NULL);
    if (err != CL_SUCCESS) {
        reportBuildFailure(programCheck, deviceId, err);
        exit(1);
    }

    kernelCheck = clCreateKernel(programCheck, KERNEL_FUNCTION_NAME, &err);
    if (!kernelCheck || err != CL_SUCCESS) {
        std::cout << "Failed to create check kernel (error " << err << "). Check the OpenCL install" << std::endl;
        exit(1);
    }

    std::cout << "Memory successfully yoinked" << std::endl;

    // The minimum escape filter applies to escaping orbits only; the anti
    // buddhabrot counts the bounded ones, for which it means nothing.
    const unsigned int minEscape = (*anti || minEscapeIterations >= *iterations) ? 0 : minEscapeIterations;

    if (minEscapeIterations > 0 && !*anti && minEscapeIterations >= *iterations)
        std::cout << "Note: -k " << minEscapeIterations << " is not below -i " << *iterations << ", so no orbit could qualify; ignoring it" << std::endl;
    else if (minEscape > 0)
        std::cout << "Counting only orbits that escape after at least " << minEscape << " iterations" << std::endl;

    // The check pass gets a launch boundary at minEscape: the escape flags
    // read back there say which points escaped too soon. The counting pass
    // needs no such boundary.
    size_t checkGroupsBeforeMin = 0;
    size_t unusedSplit = 0;
    const std::vector<unsigned int> checkSchedule = groupSchedule(*iterations, *iterationsMax, minEscape, &checkGroupsBeforeMin);
    const std::vector<unsigned int> countSchedule = groupSchedule(*iterations, *iterationsMax, 0, &unusedSplit);

    const unsigned long int batchCells = chooseBatchSize(deviceId, count);
    const unsigned long int batchTotal = (count + batchCells - 1) / batchCells;

    std::cout << "Batches := " << batchTotal << " x " << batchCells << " points" << std::endl;


    // Built once, up front. CELLS_CURRENT used to be a -D, so a batch of a
    // different size would have needed its own clBuildProgram.
    snprintf(compileArgs, sizeof(compileArgs), "-D CELLS_PER_ROW=%u -D ANTI=%d -D USE_DOUBLE=%d -D CHECK=false -D BANKS=%u -D ROWS_PER_BANK=%lu -D SAMPLES_SIDE=%u -D SAMPLE_DOUBLE=%d", cellsPerRow, (int)*anti, PRECISION == 64 ? 1 : 0, banksUsed, rowsPerBank, samplesSide, sampleDouble ? 1 : 0);

    err = clBuildProgram(programCount, 1, &deviceId, compileArgs, NULL, NULL);
    if (err != CL_SUCCESS) {
        reportBuildFailure(programCount, deviceId, err);
        exit(1);
    }

    kernelCount = clCreateKernel(programCount, KERNEL_FUNCTION_NAME, &err);
    if (!kernelCount || err != CL_SUCCESS) {
        std::cout << "Failed to create count kernel (error " << err << "). Check the OpenCL install" << std::endl;
        exit(1);
    }

    unsigned long long escapingTotal = 0;

    createCountBuffers(context, commands, count);

    // Per point state, sized for the largest batch and kept on the device for
    // the whole render. Nothing of it ever comes back to the host but the
    // number of points that escaped.
    cl_mem zState = clCreateBuffer(context, CL_MEM_READ_WRITE, sizeof(Real) * 2 * batchCells, NULL, &err);
    cl_mem earlyFlags = clCreateBuffer(context, CL_MEM_READ_WRITE, sizeof(cl_uint) * batchCells, NULL, &err);
    cl_mem escapeList = clCreateBuffer(context, CL_MEM_READ_WRITE, sizeof(cl_uint) * batchCells, NULL, &err);
    cl_mem escapeCount = clCreateBuffer(context, CL_MEM_READ_WRITE, sizeof(cl_uint), NULL, &err);

    if (!zState || !earlyFlags || !escapeList || !escapeCount) {
        std::cout << "Failed to allocate the per point buffers. Use a lower -w" << std::endl;
        exit(1);
    }

    // Every sample pass adds into the same device resident counts, so taking
    // side * side samples per cell costs that many times the compute and no
    // more memory than one.
    const unsigned int samplesTotal = samplesSide * samplesSide;

    if (samplesTotal > 1)
        std::cout << "Samples per cell := " << samplesTotal << " (" << samplesSide << 'x' << samplesSide << " stratified)" << std::endl;

    const size_t groupsPerPass = checkSchedule.size() + countSchedule.size();
    Progress progress((unsigned long long)samplesTotal * batchTotal * groupsPerPass);

    for (unsigned int sample = 0; sample < samplesTotal; ++sample) {
        for (unsigned long int batchStart = 0; batchStart < count; batchStart += batchCells) {
            const cl_uint batch = (cl_uint)((count - batchStart) < batchCells ? (count - batchStart) : batchCells);
            const cl_uint zero = 0;

            err = clEnqueueFillBuffer(commands, escapeCount, &zero, sizeof(zero), 0, sizeof(cl_uint), 0, NULL, NULL);
            if (minEscape > 0)
                err |= clEnqueueFillBuffer(commands, earlyFlags, &zero, sizeof(zero), 0, sizeof(cl_uint) * batch, 0, NULL, NULL);

            if (err != CL_SUCCESS) {
                std::cout << "Failed to reset the per point buffers (error " << err << ")" << std::endl;
                exit(1);
            }

            for (size_t g = 0; g < checkSchedule.size(); ++g) {
                launchEscape(commands, kernelCheck, deviceId, zState, earlyFlags, escapeList, escapeCount,
                             batchStart, sample, batch, checkSchedule[g],
                             g == 0, g + 1 == checkSchedule.size(), minEscape > 0 && g + 1 == checkGroupsBeforeMin, false);
                progress.step();
            }

            cl_uint escaping = 0;
            err = clEnqueueReadBuffer(commands, escapeCount, CL_TRUE, 0, sizeof(cl_uint), &escaping, 0, NULL, NULL);
            if (err != CL_SUCCESS) {
                std::cout << "Failed to read the escape count (error " << err << ")" << std::endl;
                exit(1);
            }

            escapingTotal += escaping;

            for (size_t g = 0; g < countSchedule.size(); ++g) {
                if (escaping > 0)
                    launchEscape(commands, kernelCount, deviceId, zState, earlyFlags, escapeList, escapeCount,
                                 batchStart, sample, escaping, countSchedule[g], g == 0, false, false, true);
                progress.step();
            }
        }
    }

    clReleaseMemObject(zState);
    clReleaseMemObject(earlyFlags);
    clReleaseMemObject(escapeList);
    clReleaseMemObject(escapeCount);

    progress.finish();

    // One read back for the whole render, rather than one per iteration group
    // per batch. maxCount comes from the same single pass.
    // Straight into the caller's array: a second host copy is another 9.6 GB
    // at -w 48973, which -B, holding three bands at once, cannot spare.
    static_assert(sizeof(cl_uint) == sizeof(unsigned int), "counts are read back in place");
    readCountBuffers(commands, reinterpret_cast<cl_uint*>(*g_cellsGPU));
    releaseCountBuffers();

    for (unsigned long int i = 0; i < count; ++i)
        if ((*g_cellsGPU)[i] > *g_maxCount)
            *g_maxCount = (*g_cellsGPU)[i];

    std::cout << "Correctly escaping points found := " << escapingTotal << '/' << (unsigned long long)count * samplesTotal << std::endl;

    if (escapingTotal == 0)
        std::cout << "No points escape, so there is nothing to render" << std::endl;

    clReleaseKernel(kernelCheck);
    clReleaseProgram(programCheck);
    clReleaseKernel(kernelCount);
    clReleaseProgram(programCount);
    clReleaseCommandQueue(commands);
    clReleaseContext(context);
    // clReleaseDevice is deliberately not called: the device came from
    // clGetDeviceIDs, which does not retain it.

}

int loadTextFromFile(const char* filename, char** fileString, size_t* stringLength) {
    size_t length = 0;

    std::string p(filename);

    FILE* file = fopen(p.c_str(), "rb");
    if (file == NULL) {
        std::cout << "Error: Couldn't read the program file" << std::endl;
        return 1;
    }
    fseek(file, 0, SEEK_END);
    const long reported = ftell(file);
    if (reported < 0) {
        std::cout << "Error: Couldn't size the program file" << std::endl;
        fclose(file);
        return 1;
    }
    length = (size_t)reported;
    rewind(file); // reset the file pointer so that 'fread' reads from the front
    *fileString = (char*)malloc(length + 1);
    if (*fileString == NULL) {
        fclose(file);
        return 1;
    }
    (*fileString)[length] = '\0';
    const size_t read = fread(*fileString, sizeof(char), length, file);
    fclose(file);

    // Previously unchecked, which would have handed a partially filled buffer
    // to the OpenCL compiler.
    if (read != length) {
        std::cout << "Error: Couldn't read the whole program file" << std::endl;
        free(*fileString);
        *fileString = NULL;
        return 1;
    }

    (*fileString)[length] = '\0';

    *stringLength = length;

    return 0;
}
