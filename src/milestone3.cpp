/**
*
* milestone3.cpp : This file contains the 'main' function. Program execution begins and ends there.
*
*/
#include "cache-manager.hpp"
#include "benchmark.hpp"

#include <iostream>
#include <fstream>
#include <string>
#include <chrono>
#include <random>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <limits>
#include <thread>
#include <mutex>
#include <vector>
#include <algorithm>
#include <atomic>

#include "json.hpp"

using json = nlohmann::json;

#define _CRT_SECURE_NO_WARNINGS
#define CONFIG_FILE "milestone3_config.json"

// Global output file stream
std::ofstream outFileStream;

// Mutex for thread-safe logging
std::mutex logMutex;

std::ofstream& getOutFile() {
    return outFileStream;
}

void setOutFile(const std::string& filePath) {
    if (outFileStream.is_open()) {
        outFileStream.close();
    }
    outFileStream.open(filePath);
    if (!outFileStream.is_open()) {
        std::cerr << "Failed to open file: " << filePath << std::endl;
    }
}

/**
 * logToFileAndConsole
 * 
 * @brief Logs a message to both the console and the output file in a thread-safe manner.
 * @param message   The message to log.
 */
void logToFileAndConsole(const std::string& message) {
    std::lock_guard<std::mutex> lock(logMutex); // Locks mutex for the duration of this function
    std::ofstream& outFile = getOutFile();
    std::cout << message << std::endl;
    outFile << message << std::endl;
}

// Structure to hold statistics for one cache manager method
struct MethodStats {
    long long calls = 0;
    double totalTime = 0.0;
    double minTime = std::numeric_limits<double>::max();    // initialized to max so any real time will be lower
    double maxTime = std::numeric_limits<double>::lowest(); // initialized to lowest so any real time will be higher

    // Updates stats after a method call finishes
    void record(double elapsed) {
        ++calls;
        totalTime += elapsed;
        if (elapsed < minTime) minTime = elapsed;
        if (elapsed > maxTime) maxTime = elapsed;
    }

    // Adds the thread-local stats to the global stats, once all threads are done
    void merge(const MethodStats& other) {
        if (other.calls == 0) return;
        calls += other.calls;
        totalTime += other.totalTime;
        if (other.minTime < minTime) minTime = other.minTime;
        if (other.maxTime > maxTime) maxTime = other.maxTime;
    }

    double avgTime() const {
        return calls > 0 ? totalTime / static_cast<double>(calls) : 0.0;
    }
};

// Global per-method stats accumulated across all threads
MethodStats globalGetItemStats;
MethodStats globalAddStats;
MethodStats globalContainsStats;
MethodStats globalRemoveStats;
std::mutex statsMutex;

// Atomic counter for unique add() keys (always > 1000 per spec)
std::atomic<int> addKeyCounter{1001};

/**
*
* benchmarkThread
*
* @brief Thread function that runs benchmark iterations against the Cache Manager.
*        Each iteration cycles through the dynamic method sequence, times each call,
*        then logs a per-iteration row. Local stats are merged into global stats on exit.
*
* @param threadId              1-based thread identifier
* @param testIterations        number of iterations to run
* @param sleepInterval         seconds to sleep between iterations (0 = no sleep)
* @param testSize              initial cache load size (used for key range [1, testSize])
* @param methodSeq             shuffled sequence of method codes (0=getItem,1=add,2=contains,3=remove)
* @param cm                    reference to the shared CacheManager instance
*/
void benchmarkThread(
    int threadId,
    int testIterations,
    int sleepInterval,
    int testSize,
    const std::vector<int>& methodSeq,
    cache::CacheManager<int, std::string, bench::TbbBench>& cm)
{
    // Random number generator for hit/miss keys
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<int> hitDist(1, testSize);

    // Each thread maintains its own local stats, merged into global stats at the end of the thread
    MethodStats localGetItem, localAdd, localContains, localRemove;

    for (int iter = 1; iter <= testIterations; ++iter) {
        // Track aggregate timing across all calls in this iteration for the table row
        long long iterCalls = 0;
        double iterTotal = 0.0;
        double iterMin = std::numeric_limits<double>::max();
        double iterMax = std::numeric_limits<double>::lowest();

        for (int code : methodSeq) {
            double elapsed = 0.0;

            if (code == 0) { // getItem — hit range [1, testSize]
                int key = hitDist(gen);
                auto t0 = std::chrono::high_resolution_clock::now();
                cm.getItem(key);
                auto t1 = std::chrono::high_resolution_clock::now();
                elapsed = std::chrono::duration<double>(t1 - t0).count();
                localGetItem.record(elapsed);

            } else if (code == 1) { // add — unique keys > 1000 per spec
                int key = addKeyCounter.fetch_add(1);
                std::string val = "value_" + std::to_string(key);
                auto t0 = std::chrono::high_resolution_clock::now();
                cm.add(key, val);
                auto t1 = std::chrono::high_resolution_clock::now();
                elapsed = std::chrono::duration<double>(t1 - t0).count();
                localAdd.record(elapsed);

            } else if (code == 2) { // contains — check existing key [1, testSize]
                int key = hitDist(gen);
                auto t0 = std::chrono::high_resolution_clock::now();
                cm.contains(key);
                auto t1 = std::chrono::high_resolution_clock::now();
                elapsed = std::chrono::duration<double>(t1 - t0).count();
                localContains.record(elapsed);

            } else if (code == 3) { // remove — preloaded key [1, testSize]
                int key = hitDist(gen);
                auto t0 = std::chrono::high_resolution_clock::now();
                cm.remove(key);
                auto t1 = std::chrono::high_resolution_clock::now();
                elapsed = std::chrono::duration<double>(t1 - t0).count();
                localRemove.record(elapsed);
            }

            ++iterCalls;
            iterTotal += elapsed;
            if (elapsed < iterMin) iterMin = elapsed;
            if (elapsed > iterMax) iterMax = elapsed;
        }

        // Format iteration end time as HH:MM:SS
        auto iterEnd = std::chrono::system_clock::now();
        std::time_t iterEndTime = std::chrono::system_clock::to_time_t(iterEnd);
        std::tm iterEndTm = *std::localtime(&iterEndTime);
        std::ostringstream endTimeStream;
        endTimeStream << std::put_time(&iterEndTm, "%H:%M:%S");

        double iterAvg = iterCalls > 0 ? iterTotal / static_cast<double>(iterCalls) : 0.0;

        // Log per-iteration row: threadId  endTime  iter#  avg  min  max
        logToFileAndConsole(
            std::to_string(threadId) + "\t\t" +
            endTimeStream.str() + "\t\t" +
            std::to_string(iter) + "\t\t" +
            std::to_string(iterAvg) + "s\t" +
            std::to_string(iterMin) + "s\t" +
            std::to_string(iterMax) + "s"
        );

        // Sleep between iterations to slow down benchmark, preventing oversaturation of cache manager
        if (sleepInterval > 0) {
            std::this_thread::sleep_for(std::chrono::seconds(sleepInterval));
        }
    }

    // Merge local per-method stats into global stats under mutex
    {
        std::lock_guard<std::mutex> lock(statsMutex);
        globalGetItemStats.merge(localGetItem);
        globalAddStats.merge(localAdd);
        globalContainsStats.merge(localContains);
        globalRemoveStats.merge(localRemove);
    }
}


/**
*
* timeWrapper
*
* @brief Orchestrates the full benchmark: reads ratios from testcaseFile, builds a dynamic
*        method sequence, loads the cache, spawns degreeOfParallelism threads, then prints
*        per-method aggregate statistics, clear time, and total run time.
*
* @param config     parsed milestone3_config.json
*/
void timeWrapper(json config) {
    auto start = std::chrono::system_clock::now();
    std::time_t startTime = std::chrono::system_clock::to_time_t(start);
    std::cout << "\nStarting computation at " << std::ctime(&startTime);

    int testSize             = config["Milestone3"][0]["defaultVariables"][0]["testSize"];
    int testIterations       = config["Milestone3"][0]["defaultVariables"][0]["testIterations"];
    int degreeOfParallelism  = config["Milestone3"][0]["defaultVariables"][0]["degreeOfParallelism"];
    int sleepInterval        = config["Milestone3"][0]["defaultVariables"][0]["sleepInterval"];

    // Load ratioOfMethods from testcase file
    std::string testcaseFilePath = config["Milestone3"][0]["files"][0]["testcaseFile"];
    std::ifstream testcaseFile(testcaseFilePath);
    if (!testcaseFile.is_open()) {
        std::cerr << "Error opening testcase file: " << testcaseFilePath << std::endl;
        return;
    }
    json cases;
    testcaseFile >> cases;
    testcaseFile.close();

    int getItemRatio  = cases["CacheManagerBenchmark"][0]["testCase1"][0]["ratioOfMethods"][0]["getItem"];
    int addRatio      = cases["CacheManagerBenchmark"][0]["testCase1"][0]["ratioOfMethods"][0]["add"];
    int containsRatio = cases["CacheManagerBenchmark"][0]["testCase1"][0]["ratioOfMethods"][0]["contains"];
    int removeRatio   = cases["CacheManagerBenchmark"][0]["testCase1"][0]["ratioOfMethods"][0]["remove"];

    logToFileAndConsole("\nratioOfMethods (from " + testcaseFilePath + "):");
    logToFileAndConsole("\tgetItem:  " + std::to_string(getItemRatio));
    logToFileAndConsole("\tadd:      " + std::to_string(addRatio));
    logToFileAndConsole("\tcontains: " + std::to_string(containsRatio));
    logToFileAndConsole("\tremove:   " + std::to_string(removeRatio));

    // Build dynamic method sequence (proportional round-robin, shuffled)
    // Method codes: 0=getItem, 1=add, 2=contains, 3=remove
    std::vector<int> methodSeq;
    methodSeq.insert(methodSeq.end(), getItemRatio,  0);
    methodSeq.insert(methodSeq.end(), addRatio,      1);
    methodSeq.insert(methodSeq.end(), containsRatio, 2);
    methodSeq.insert(methodSeq.end(), removeRatio,   3);
    std::shuffle(methodSeq.begin(), methodSeq.end(), std::mt19937{std::random_device{}()});

    // Allocate cache manager and time the initial load
    cache::CacheManager<int, std::string, bench::TbbBench> cm;

    auto startOfLoad = std::chrono::system_clock::now();
    for (int key = 1; key <= testSize; ++key) {
        std::string value = "Test value for key: " + std::to_string(key);
        cm.add(key, value);
    }
    auto endOfLoad = std::chrono::system_clock::now();
    std::chrono::duration<double> dataLoadTime = endOfLoad - startOfLoad;
    logToFileAndConsole("\nTime to load initial " + std::to_string(testSize) +
                        " entries: " + std::to_string(dataLoadTime.count()) + "s");

    // Reset add key counter so new keys are always > max(testSize, 1000)
    addKeyCounter.store(std::max(testSize + 1, 1001));

    // Reset global stats from any previous benchmarks before spawning threads
    {
        std::lock_guard<std::mutex> lock(statsMutex);
        globalGetItemStats = MethodStats{};
        globalAddStats     = MethodStats{};
        globalContainsStats = MethodStats{};
        globalRemoveStats  = MethodStats{};
    }

    // Output per-iteration table header
    logToFileAndConsole("\nthreadId\tend time\titer #\t\tavg\t\t\tmin\t\t\tmax");

    // Spawn degreeOfParallelism threads
    std::vector<std::thread> threads;
    threads.reserve(degreeOfParallelism);
    for (int t = 0; t < degreeOfParallelism; ++t) {
        // Each thread receives thread ID, # of iterations, sleep interval, test size, method sequence, and a ref to the shared cm
        threads.emplace_back(benchmarkThread,
                             t + 1, testIterations, sleepInterval,
                             testSize, std::cref(methodSeq), std::ref(cm));
    }
    // Wait for all threads to finish
    for (auto& th : threads) {
        th.join();
    }

    // Print per-method aggregate stats across all threads
    logToFileAndConsole("\n\n--- Aggregate Method Statistics (all threads combined) ---");
    logToFileAndConsole("method\t\ttotal calls\tavg time\t\tmin time\t\tmax time");

    auto printMethodStats = [](const std::string& name, const MethodStats& s) {
        std::string line = name + "\t\t" + std::to_string(s.calls) + "\t\t";
        if (s.calls > 0) {
            line += std::to_string(s.avgTime()) + "s\t\t" +
                    std::to_string(s.minTime) + "s\t\t" +
                    std::to_string(s.maxTime) + "s";
        } else {
            line += "N/A\t\t\tN/A\t\t\tN/A";
        }
        logToFileAndConsole(line);
    };

    printMethodStats("getItem",  globalGetItemStats);
    printMethodStats("add",      globalAddStats);
    printMethodStats("contains", globalContainsStats);
    printMethodStats("remove",   globalRemoveStats);

    // Time and run the final clear()
    auto clearStart = std::chrono::system_clock::now();
    cm.clear();
    auto clearEnd = std::chrono::system_clock::now();
    std::chrono::duration<double> clearElapsed = clearEnd - clearStart;
    logToFileAndConsole("\nTime to clear cache: " + std::to_string(clearElapsed.count()) + "s");

    // Total run time
    auto finalEnd = std::chrono::system_clock::now();
    std::chrono::duration<double> totalElapsed = finalEnd - start;
    std::time_t endTime = std::chrono::system_clock::to_time_t(finalEnd);

    std::cout << "\nFinished computation at " << std::ctime(&endTime)
              << "Total elapsed time: " << totalElapsed.count() << "s\n";
    logToFileAndConsole("\nTotal elapsed time: " + std::to_string(totalElapsed.count()) + "s");

    // Print Cache Manager internal benchmark results
    std::cout << "\nCache Manager statistics:\n";
    auto benchmarkResults = cm.benchmark();
    bench::printBenchmark(benchmarkResults);
}


/**
*
* runBenchmark
*
* @brief Reads and logs all configuration parameters, then delegates to timeWrapper.
*
* @param config     parsed milestone3_config.json
*/
void runBenchmark(json config) {
    std::string testType        = config["Milestone3"][0]["defaultVariables"][0]["testType"];
    int testSize                = config["Milestone3"][0]["defaultVariables"][0]["testSize"];
    int testIterations          = config["Milestone3"][0]["defaultVariables"][0]["testIterations"];
    int degreeOfParallelism     = config["Milestone3"][0]["defaultVariables"][0]["degreeOfParallelism"];
    int sleepInterval           = config["Milestone3"][0]["defaultVariables"][0]["sleepInterval"];

    logToFileAndConsole("\nProcessing benchmark.");
    logToFileAndConsole("\nConfiguration for benchmark run:");
    logToFileAndConsole("\ttestType:            " + testType);
    logToFileAndConsole("\ttestSize:            " + std::to_string(testSize));
    logToFileAndConsole("\ttestIterations:      " + std::to_string(testIterations));
    logToFileAndConsole("\tdegreeOfParallelism: " + std::to_string(degreeOfParallelism));
    logToFileAndConsole("\tsleepInterval:       " + std::to_string(sleepInterval) + "s");

    timeWrapper(config);

    logToFileAndConsole("\nFinished processing benchmark.");
}


/**
*
* main
*
* Reads milestone3_config.json, opens the output file, and runs the benchmark.
*/
int main() {
    std::ifstream configFile(CONFIG_FILE);
    if (!configFile.is_open()) {
        std::cerr << "Error opening config file!" << std::endl;
        return 1;
    }

    json config;
    configFile >> config;
    configFile.close();

    std::string outputFilePath = config["Milestone3"][0]["files"][0]["outputFile"];
    std::string errorFilePath  = config["Milestone3"][0]["files"][0]["errorLogFile"];

    setOutFile(outputFilePath);
    std::ofstream& outFile = getOutFile();

    runBenchmark(config);

    logToFileAndConsole("\n\nEnd of tests.");

    outFile.close();
    return 0;
}
