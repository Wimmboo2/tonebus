#pragma once

#include <string>
#include <vector>

namespace tonebus {

struct BenchRow {
    std::string scenario;
    int blockSize = 128;
    double budgetUs = 0.0;
    double avgUs = 0.0;
    double p99Us = 0.0;
    double maxUs = 0.0;
    double singleCoreCpuPct = 0.0;
    double totalSystemCpuPct = 0.0;
    int underruns = 0;
    bool allFinite = true;
};

struct BenchReport {
    int sampleRateHz = 48000;
    int durationSecPerRun = 10;
    int hardwareThreads = 1;
    double baselineRssMb = 0.0;
    double loadedRssMb = 0.0;
    double steadyRssMb = 0.0;
    double peakRssMb = 0.0;
    std::vector<BenchRow> rows;
    bool ok = true;
};

BenchReport runPerformanceBenchmarkData();
std::string formatBenchmarkReport(const BenchReport& report);
std::string runPerformanceBenchmark();

}  // namespace tonebus
