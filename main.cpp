#include "saliency_analyzer.h"
#include <iostream>
#include <vector>
#include <fstream>
#include <cstdlib>

// repository configurations
std::map<std::string, RepoConfig> getRepoConfigs() {
    std::map<std::string, RepoConfig> configs;
    
    // LevelDB
    RepoConfig leveldb;
    leveldb.name = "leveldb";
    leveldb.path = "./repos/leveldb";
    leveldb.include_paths = {"include", "include/leveldb", "port", "helpers/memenv"};
    leveldb.input_dirs = {"include", "db", "table", "util", "port", "helpers"};
    configs["leveldb"] = leveldb;
    
    // Redis
    RepoConfig redis;
    redis.name = "redis";
    redis.path = "./repos/redis";
    redis.include_paths = {"libraries/liblmdb"};
    redis.input_dirs = {"libraries/liblmdb"};
    configs["redis"] = redis;
    
    // SQLite
    RepoConfig sqlite;
    sqlite.name = "sqlite";
    sqlite.path = "./repos/sqlite";
    sqlite.include_paths = {"src"};
    sqlite.input_dirs = {"src"};
    configs["sqlite"] = sqlite;
    
    return configs;
}

void generateDoxyfile(const RepoConfig& config) {
    std::string doxyfile_path = config.path + "/Doxyfile";
    std::ofstream doxy(doxyfile_path);
    
    doxy << "# Doxyfile for " << config.name << "\n\n";
    
    doxy << "PROJECT_NAME           = \"" << config.name << "\"\n";
    doxy << "OUTPUT_DIRECTORY       = doxygen\n";
    doxy << "GENERATE_HTML          = NO\n";
    doxy << "GENERATE_XML           = YES\n";
    doxy << "EXTRACT_ALL            = YES\n";
    doxy << "EXTRACT_PRIVATE        = YES\n";
    doxy << "EXTRACT_STATIC         = YES\n";
    doxy << "RECURSIVE              = YES\n\n";
    
    doxy << "HAVE_DOT               = YES\n";
    doxy << "UML_LOOK               = YES\n";
    doxy << "CALL_GRAPH             = YES\n";
    doxy << "CALLER_GRAPH           = YES\n";
    doxy << "DOT_IMAGE_FORMAT       = svg\n\n";
    
    // include paths
    if (!config.include_paths.empty()) {
        doxy << "INCLUDE_PATH           = ";
        for (size_t i = 0; i < config.include_paths.size(); i++) {
            if (i > 0) doxy << " ";
            doxy << config.include_paths[i];
        }
        doxy << "\n\n";
    }
    
    // input directories
    if (!config.input_dirs.empty()) {
        doxy << "INPUT                  = ";
        for (size_t i = 0; i < config.input_dirs.size(); i++) {
            if (i > 0) doxy << " ";
            doxy << config.input_dirs[i];
        }
        doxy << "\n\n";
    }
    
    doxy << "FILE_PATTERNS          = *.c *.cc *.cpp *.h *.hpp\n";
    doxy << "EXCLUDE_PATTERNS       = */test/* */tests/* */example/* */benchmark/*\n";
    
    doxy.close();
    std::cout << "Generated Doxyfile at: " << doxyfile_path << std::endl;
}

void runDoxygen(const RepoConfig& config) {
    std::cout << "\nRunning Doxygen for " << config.name << "..." << std::endl;
    
    std::string cmd = "cd " + config.path + " && doxygen Doxyfile 2>&1 | grep -E '(Parsing|Generating)'";
    int result = system(cmd.c_str());
    
    if (result == 0) {
        std::cout << "Doxygen completed successfully" << std::endl;
    } else {
        std::cout << "Warning: Doxygen may have encountered issues" << std::endl;
    }
}

void analyzeRepository(const RepoConfig& config) {
    std::cout << "\n" << std::string(80, '=') << std::endl;
    std::cout << "Analyzing: " << config.name << std::endl;
    std::cout << std::string(80, '=') << std::endl;
    
    // generate and run Doxygen
    generateDoxyfile(config);
    runDoxygen(config);
    
    // run saliency analysis
    SaliencyAnalyzer analyzer(config.path);
    analyzer.analyze();
    
    // print results
    analyzer.printTopFiles(20);
    
    // generate report
    std::string report_file = config.name + "_saliency_report.csv";
    analyzer.generateReport(report_file);
}

int main(int argc, char* argv[]) {
    auto configs = getRepoConfigs();
    
    if (argc > 1) {
        // analyze specific repository
        std::string repo_name = argv[1];
        
        if (configs.count(repo_name) == 0) {
            std::cerr << "Unknown repository: " << repo_name << std::endl;
            std::cerr << "Available repositories: ";
            for (const auto& [name, _] : configs) {
                std::cerr << name << " ";
            }
            std::cerr << std::endl;
            return 1;
        }
        
        analyzeRepository(configs[repo_name]);
    } else {
        // analyze all repositories
        for (const auto& [name, config] : configs) {
            try {
                analyzeRepository(config);
            } catch (const std::exception& e) {
                std::cerr << "\nError analyzing " << name << ": " << e.what() << std::endl;
            }
        }
        
        std::cout << "\n" << std::string(80, '=') << std::endl;
        std::cout << "All analyses complete!" << std::endl;
        std::cout << std::string(80, '=') << std::endl;
    }
    
    return 0;
}
