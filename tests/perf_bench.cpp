#include <iostream>
#include "../src/engine/perf_bench.h"

int main() {
    const auto report = tonebus::runPerformanceBenchmarkData();
    std::cout << tonebus::formatBenchmarkReport(report);
    return report.ok ? 0 : 1;
}
