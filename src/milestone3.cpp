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

#include "json.hpp"

using json = nlohmann::json;

#define _CRT_SECURE_NO_WARNINGS
#define CONFIG_FILE "milestone2_config.json"

// Global variable to be used for logging output
std::ofstream outFileStream;

/**
*
* getOutFile
*
* @brief function to return pointer to outFile
*
* @param        none
*
* @return       pointer to output file
*/
std::ofstream& getOutFile() {
    return outFileStream;
}


/**
*
* setOutFile
*
* @brief function to set path and open output file
*
* @param filePath       the path to output file
*
* @return               nothing
*/
void setOutFile(const std::string& filePath) {
    // Close the current file if it's already open
    if (outFileStream.is_open()) {
        outFileStream.close();
    }

    // Open the new file
    outFileStream.open(filePath);
    if (!outFileStream.is_open()) {
        std::cerr << "Failed to open file: " << filePath << std::endl;
    }
}

/**
 * logToFileAndConsole
 *
 * @brief Logs a message to both the console and the output file.
 *
 * This helper function prints a message to the console and writes the same
 * message to the output file.
 *
 * @param message The message to log
 */
void logToFileAndConsole(std::string message) {
    // Get the output file
    std::ofstream& outFile = getOutFile();

    std::cout << message << std::endl;  // Print to console 
    outFile << message << std::endl;  // Write to file
}

/**
*
* cacheManagerFunctionalityTest
*
* @brief calls CacheManager functions and validates expected behavior
*
* @param    config              benchmark config
* @param    cm                  cache manager with integer key, string value, TBB benchmark
*
* @return   nothing, but output is sent to console and written to output file
*/
void cacheManagerFunctionalityTest(json config, cache::CacheManager<int, std::string, bench::TbbBench> &cm) {
    int testSize = config["Milestone2"][0]["defaultVariables"][0]["testSize"];

    // generate a randome key to retrieve
    std::random_device rd;                              // 1. create instance of random device
    std::mt19937 gen(rd());                             // 2. instantiate mersenne twister random number generator, generates seed for random number generator
    std::uniform_int_distribution<int> distr(1, testSize);   // 3. instantiate class that generates uniformly distributed random numbers within the range 1 to test size
    int testKey = distr(gen);                           // 4. generate the random number using distr()
    int existingKey = testKey;

    // get the value from the Cache Manager for testKey
    // (this is the actual call for the test)
    auto val = cm.getItem(testKey);
    
    // if (val) {
    //    logToFileAndConsole("Retrieved key: " + std::to_string(testKey) + "; with value: '" + *val + "'");
    // } else {
    //    logToFileAndConsole("Key: " + std::to_string(testKey) + " not found (NOT EXPECTED!!!!");
    // }
    
    // try one that is not in the cache
    testKey = testKey * 1000;
    val = cm.getItem(testKey);

    // if (val) {
    //    logToFileAndConsole("Retrieved key: " + std::to_string(testKey) + "; with value (NOT EXPECTED!!!): " + *val);
    // } else {
    //    logToFileAndConsole("Key: " + std::to_string(testKey) + " not found (expected)!");
    // }

    // contains/add/remove sequence for cache manager functionality validation
    int newKey = testSize + distr(gen);
    while (cm.contains(newKey)) {
        ++newKey;
    }

    // 1) contains(newKey) should be false
    bool hasNewKeyBeforeAdd = cm.contains(newKey);
    // if (!hasNewKeyBeforeAdd) {
    //     logToFileAndConsole("PASS: contains(" + std::to_string(newKey) + ") returned false before add.");
    // } else {
    //     logToFileAndConsole("FAIL: contains(" + std::to_string(newKey) + ") returned true before add.");
    // }

    // 2) add(newKey, value)
    std::string newValue = "Test value for new key: " + std::to_string(newKey);
    bool addResult = cm.add(newKey, newValue);
    // logToFileAndConsole((addResult ? "PASS" : "FAIL") + std::string(": add(") + std::to_string(newKey) + ") returned " + (addResult ? "true" : "false") + ".");

    // 3) contains(newKey) should now be true
    bool hasNewKeyAfterAdd = cm.contains(newKey);
    // if (hasNewKeyAfterAdd) {
    //     logToFileAndConsole("PASS: contains(" + std::to_string(newKey) + ") returned true after add.");
    // } else {
    //     logToFileAndConsole("FAIL: contains(" + std::to_string(newKey) + ") returned false after add.");
    // }

    // 4) contains(existingKey) should be true
    bool hasExistingKeyBeforeRemove = cm.contains(existingKey);
    // if (hasExistingKeyBeforeRemove) {
    //     logToFileAndConsole("PASS: contains(" + std::to_string(existingKey) + ") returned true before remove.");
    // } else {
    //     logToFileAndConsole("FAIL: contains(" + std::to_string(existingKey) + ") returned false before remove.");
    // }

    // 5) remove(existingKey)
    bool removeResult = cm.remove(existingKey);
    // logToFileAndConsole((removeResult ? "PASS" : "FAIL") + std::string(": remove(") + std::to_string(existingKey) + ") returned " + (removeResult ? "true" : "false") + ".");

    // 6) contains(existingKey) should now be false
    bool hasExistingKeyAfterRemove = cm.contains(existingKey);
    // if (!hasExistingKeyAfterRemove) {
    //     logToFileAndConsole("PASS: contains(" + std::to_string(existingKey) + ") returned false after remove.");
    // } else {
    //     logToFileAndConsole("FAIL: contains(" + std::to_string(existingKey) + ") returned true after remove.");
    // }
    
}

/**
*
* timeWrapper 
* 
* @brief Simple wrapper function that times a limited number of functions
*
* @param    config              benchmark config
*
* @return   nothing, but output is sent to console and written to output file
*/
void timeWrapper(json config) {
    // set the start time
    auto start = std::chrono::system_clock::now();                              // 1. returns time_point object representing the current time
    std::time_t startTime = std::chrono::system_clock::to_time_t(start);       // 2. converts to time_t object, representing the number of seconds since Unix epoch (Jan 1, 1970)

    // output some helpful comments to the console
    std::cout << "\nStarting computation at " << std::ctime(&startTime);

    // need to write out the data for each timed iteration in the following format:
    // 
    // iter#    end time    elapsed time     
    // 
    // 1        <time1>     10
    // 2        <time2>     9
    // 3        <time3>     11
    // ...
    //
    // aggregated statistics:
    //
    // avg      min         max
    //
    // 10       9           11

    int testSize = config["Milestone2"][0]["defaultVariables"][0]["testSize"];
    int testIterations = config["Milestone2"][0]["defaultVariables"][0]["testIterations"];
    
    // Allocate the cache manager
    cache::CacheManager<int, std::string, bench::TbbBench> cm;

    // measure the time it takes to load all the initial data into the cache
    auto startOfLoad = std::chrono::system_clock::now();

    // Loads test data into the cache 
    for (auto key = 1; key <= testSize; ++key) {
        std::string value = "Test value for key: " + std::to_string(key);
        cm.add(key, value);
        // logToFileAndConsole("Added key: " + std::to_string(key) + "; value: '" + value + "'");
    }

    auto endOfLoad = std::chrono::system_clock::now();
    std::chrono::duration<double> dataLoadTime = endOfLoad - startOfLoad;
    logToFileAndConsole("\nTime taken to load initial data into cache: " + std::to_string(dataLoadTime.count()) + "s");

    // write out the header line for benchmark output file
    // Layout: iter#        end time    elapsed time       
    //              1        <time1>     10 (in seconds)
    logToFileAndConsole("\niter#\t\tend time\telapsed time");

    // track aggregate elapsed statistics across all iterations
    double averageElapsed = 0.0;
    double minElapsed = std::numeric_limits<double>::max();
    double maxElapsed = std::numeric_limits<double>::lowest();

    // call the specific functions to time
    for (int i = 1; i < testIterations + 1; i++) {
        auto curIterStart = std::chrono::system_clock::now();   

        // add more functions here
        cacheManagerFunctionalityTest(config, cm);

        auto curIterEnd = std::chrono::system_clock::now();                  
        std::chrono::duration<double> elapsedSeconds = curIterEnd - curIterStart;
        double elapsed = elapsedSeconds.count();

        averageElapsed += elapsed;
        if (elapsed < minElapsed) {
            minElapsed = elapsed;
        }
        if (elapsed > maxElapsed) {
            maxElapsed = elapsed;
        }

        std::time_t iterEndTime = std::chrono::system_clock::to_time_t(curIterEnd); // convert to time_t object
        std::tm iterEndTm = *std::localtime(&iterEndTime);                          // breaks the time_t obj to a tm struct (has fields for hours, mins, secs, etc)
        std::ostringstream endTimeStream;                                           // create stream to format the end time
        endTimeStream << std::put_time(&iterEndTm, "%H:%M:%S");                     // read iterEndTm struct into stream and format as HH:MM:SS
        std::string endTimeString = endTimeStream.str();                            // end time in HH:MM:SS of when that iteration finished

        logToFileAndConsole(std::to_string(i) + "\t\t" + endTimeString + "\t" + std::to_string(elapsed) + "s");
    }

    // output the aggregated statistics
    logToFileAndConsole("\n\naggregated statistics:\n\navg\t\t\t\tmin\t\t\t\tmax");
    if (testIterations > 0) {
        averageElapsed = averageElapsed / static_cast<double>(testIterations);
        logToFileAndConsole(std::to_string(averageElapsed) + "\t\t" + std::to_string(minElapsed) + "\t\t" + std::to_string(maxElapsed));
    } else {
        logToFileAndConsole("0.000000\t\tN/A\t\tN/A");
    }
    

    // execute and time the call to cm.clear() once after all iterations
    auto clearStart = std::chrono::system_clock::now();
    cm.clear();
    auto clearEnd = std::chrono::system_clock::now();
    std::chrono::duration<double> clearElapsed = clearEnd - clearStart;
    logToFileAndConsole("\nTime taken to clear cache after all iterations: " + std::to_string(clearElapsed.count()) + "s");

    // set the end time
    auto finalEnd = std::chrono::system_clock::now();

    std::chrono::duration<double> elapsedSeconds = finalEnd - start;
    std::time_t endTime = std::chrono::system_clock::to_time_t(finalEnd);

    std::cout << "\nFinished computation at " << std::ctime(&endTime)
        << "\nNumber of Iterations: " << testIterations
        << "\nElapsed time: " << elapsedSeconds.count() << "s";

    // print out the cache manager results
    std::cout << "\n\nCache Manager statistics:\n";
    auto benchmarkResults = cm.benchmark();
    bench::printBenchmark(benchmarkResults);

    return;
}


/**
*
* runBenchmark
*
* @brief run the benchmark
*
* @param    config          json configuration
*
* @return                   nothing, but output is sent to console and written to output file
*/
void runBenchmark(json config) {
    // Retrieve configured test cache size and iterations
    int testSize = config["Milestone2"][0]["defaultVariables"][0]["testSize"];
    int testIterations = config["Milestone2"][0]["defaultVariables"][0]["testIterations"];

    logToFileAndConsole("\nProcessing benchmark.");
    logToFileAndConsole("\n\nConfiguration for benchmark run:");
    logToFileAndConsole("\n\ttestSize: " + std::to_string(testSize));
    logToFileAndConsole("\ttestIterations: " + std::to_string(testIterations));

    // call to the timing wrapper (i.e., the actual test)
    timeWrapper(config);

    logToFileAndConsole("\nFinished processing benchmark.");
}

/**
*
* main
*
* main function which does the following:
*   read config file for input file, output file, error file, hash table size and FIFO size
*   create a hash table
*   for each of the test case
*       process test cases - display results to console and write to output file
*       print out the hash table
*       clear out hash table
*
* @param    none
*
* @return   nothing, but output is written to console and files
*/

int main() {
    // Load the config file
    std::ifstream configFile(CONFIG_FILE);
    if (!configFile.is_open()) {
        std::cerr << "Error opening config file!" << std::endl;
        return 1;
    }

    json config;
    configFile >> config;
    configFile.close();

    // Retrieve file paths from the config
    std::string outputFilePath = config["Milestone2"][0]["files"][0]["outputFile"];
    std::string errorFilePath = config["Milestone2"][0]["files"][0]["errorLogFile"];

    // Open up the outfile and set the output file path using the setter
    //
    // Treating output file differently than input and config files
    setOutFile(outputFilePath);
    std::ofstream& outFile = getOutFile();

    // Call the benchmark
    runBenchmark(config);

    logToFileAndConsole("\n\nEnd of tests.");

    // Close output file
    outFile.close();

    return 0;
}
