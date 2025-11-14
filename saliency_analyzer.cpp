#include "saliency_analyzer.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>
#include <regex>
#include <cmath>

namespace fs = std::filesystem;

SaliencyAnalyzer::SaliencyAnalyzer(const std::string& repo_path) 
    : repo_path_(repo_path) {
    public_api_dirs_ = {"include", "public", "api", "export"};
}

void SaliencyAnalyzer::analyze() {
    std::cout << "Starting saliency analysis for: " << repo_path_ << std::endl;
    
    std::cout << "\n[1/5] Building dependency graph..." << std::endl;
    buildDependencyGraph();
    
    std::cout << "[2/5] Detecting public APIs..." << std::endl;
    detectPublicAPIs();
    
    std::cout << "[3/5] Parsing Doxygen XML..." << std::endl;
    std::string doxygen_xml = repo_path_ + "/doxygen/xml";
    if (fs::exists(doxygen_xml)) {
        parseDoxygen(doxygen_xml);
    } else {
        std::cout << "  Warning: Doxygen XML not found at " << doxygen_xml << std::endl;
    }
    
    std::cout << "[4/5] Calculating PageRank..." << std::endl;
    calculatePageRank();
    
    std::cout << "[5/5] Calculating saliency scores..." << std::endl;
    calculateSaliencyScores();
    
    std::cout << "\nAnalysis complete!" << std::endl;
}

void SaliencyAnalyzer::buildDependencyGraph() {
    std::vector<std::string> extensions = {".h", ".hpp", ".hh", ".cc", ".cpp", ".c", ".cxx"};
    
    for (const auto& entry : fs::recursive_directory_iterator(repo_path_)) {
        if (!entry.is_regular_file()) continue;
        
        std::string filepath = entry.path().string();
        std::string ext = entry.path().extension().string();
        
        if (std::find(extensions.begin(), extensions.end(), ext) != extensions.end()) {
            if (filepath.find("/test") != std::string::npos ||
                filepath.find("/tests") != std::string::npos ||
                filepath.find("/example") != std::string::npos ||
                filepath.find("/benchmark") != std::string::npos) {
                continue;
            }
            
            parseIncludesFromFile(filepath);
        }
    }
    
    // calculate in-degree and out-degree
    for (auto& [file, info] : file_map_) {
        info.out_degree = info.includes.size();
        
        // count in-degree
        for (const auto& included_file : info.includes) {
            if (file_map_.count(included_file)) {
                file_map_[included_file].included_by.insert(file);
            }
        }
    }
    
    // update in-degrees
    for (auto& [file, info] : file_map_) {
        info.in_degree = info.included_by.size();
    }
    
    std::cout << "  Found " << file_map_.size() << " source files" << std::endl;
}

void SaliencyAnalyzer::parseIncludesFromFile(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return;
    
    // get relative path from repo root
    std::string rel_path = filepath;
    if (filepath.find(repo_path_) == 0) {
        rel_path = filepath.substr(repo_path_.length());
        if (rel_path[0] == '/') rel_path = rel_path.substr(1);
    }
    
    // initialize file info
    if (file_map_.count(rel_path) == 0) {
        FileInfo info;
        info.filepath = filepath;
        info.filename = fs::path(filepath).filename().string();
        file_map_[rel_path] = info;
    }
    
    // parse includes
    std::regex include_regex(R"(#include\s*[<"]([^>"]+)[>"])");
    std::string line;
    
    while (std::getline(file, line)) {
        std::smatch match;
        if (std::regex_search(line, match, include_regex)) {
            std::string included = match[1].str();
            
            std::vector<std::string> base_paths = {"", "include/", "db/", "table/", "util/", "port/", "helpers/"};
            std::vector<std::string> search_paths = base_paths;
            
            std::string topdir = fs::path(repo_path_).filename().string() + "/";
            for (const auto& b : base_paths) {
                if (!b.empty()) search_paths.push_back(topdir + b);
            }
            
            search_paths.push_back(topdir);

            for (const auto& prefix : search_paths) {
                std::string candidate = prefix + included;
                if (file_map_.count(candidate) || fs::exists(repo_path_ + "/" + candidate)) {
                    file_map_[rel_path].includes.insert(candidate);
                    break;
                }
            }
        }
    }
}

void SaliencyAnalyzer::detectPublicAPIs() {
    int count = 0;
    for (auto& [file, info] : file_map_) {
        if (isInPublicAPI(file)) {
            info.is_public_api = true;
            count++;
        }
    }
    std::cout << "  Detected " << count << " public API files" << std::endl;
}

bool SaliencyAnalyzer::isInPublicAPI(const std::string& filepath) {
    for (const auto& api_dir : public_api_dirs_) {
        if (filepath.find(api_dir + "/") == 0 || filepath.find("/" + api_dir + "/") != std::string::npos) {
            return true;
        }
    }
    return false;
}

void SaliencyAnalyzer::parseDoxygen(const std::string& xml_path) {
    DoxygenParser parser(xml_path, repo_path_);
    parser.parse();
    
    auto func_counts = parser.getFunctionCounts();
    auto class_counts = parser.getClassCounts();
    auto call_graph = parser.getCallGraph();
    
    for (auto& [file, info] : file_map_) {
        if (func_counts.count(file)) {
            info.function_count = func_counts[file];
        }
        if (class_counts.count(file)) {
            info.class_count = class_counts[file];
        }
    }
    
    // calculate call in/out degrees
    for (const auto& [caller, callees] : call_graph) {
        auto itCaller = file_map_.find(caller);
        if (itCaller == file_map_.end()) continue;
        int out_count = 0;
        for (const auto& callee : callees) {
            auto itCallee = file_map_.find(callee);
            if (itCallee != file_map_.end()) {
                itCallee->second.call_in_degree++;
                out_count++;
            }
        }
        itCaller->second.call_out_degree = out_count;
    }
}

void SaliencyAnalyzer::calculatePageRank(int iterations, double damping) {
    int n = file_map_.size();
    if (n == 0) return;
    
    // initialize PageRank
    for (auto& [file, info] : file_map_) {
        info.pagerank = 1.0 / n;
    }
    
    // iterate
    for (int iter = 0; iter < iterations; iter++) {
        std::map<std::string, double> new_ranks;
        
        for (auto& [file, info] : file_map_) {
            double rank = (1.0 - damping) / n;
            
            // sum contributions from files that include this file
            for (const auto& predecessor : info.included_by) {
                if (file_map_.count(predecessor)) {
                    const auto& pred_info = file_map_[predecessor];
                    int out_deg = std::max(1, (int)pred_info.includes.size());
                    rank += damping * pred_info.pagerank / out_deg;
                }
            }
            
            new_ranks[file] = rank;
        }
        
        // rpdate ranks
        for (auto& [file, info] : file_map_) {
            info.pagerank = new_ranks[file];
        }
    }
    
    std::cout << "  PageRank calculated for " << n << " files" << std::endl;
}

void SaliencyAnalyzer::calculateSaliencyScores() {
    // normalize metrics to [0, 1] range
    double max_in = 0, max_out = 0, max_pr = 0, max_funcs = 0, max_classes = 0;
    double max_call_in = 0, max_call_out = 0;
    
    for (const auto& [file, info] : file_map_) {
        max_in = std::max(max_in, (double)info.in_degree);
        max_out = std::max(max_out, (double)info.out_degree);
        max_pr = std::max(max_pr, info.pagerank);
        max_funcs = std::max(max_funcs, (double)info.function_count);
        max_classes = std::max(max_classes, (double)info.class_count);
        max_call_in = std::max(max_call_in, (double)info.call_in_degree);
        max_call_out = std::max(max_call_out, (double)info.call_out_degree);
    }
    
    for (auto& [file, info] : file_map_) {
        std::string ext = fs::path(file).extension().string();
        bool is_header = (ext == ".h" || ext == ".hpp" || ext == ".hh");
        bool is_source = (ext == ".c" || ext == ".cc" || ext == ".cpp" || ext == ".cxx");

        double header_in_degree_scale = is_header ? 0.7 : 1.0;

        double norm_in = max_in > 0 ? (info.in_degree / max_in) * header_in_degree_scale : 0;
        double norm_pr = max_pr > 0 ? info.pagerank / max_pr : 0;
        double norm_funcs = max_funcs > 0 ? info.function_count / max_funcs : 0;
        double norm_classes = max_classes > 0 ? info.class_count / max_classes : 0;
        double norm_call_in = max_call_in > 0 ? info.call_in_degree / max_call_in : 0;
        
        info.saliency_score = 
            0.22 * norm_in +
            0.22 * norm_pr +
            0.18 * norm_funcs +
            0.13 * norm_classes +
            0.10 * norm_call_in +
            0.08 * (info.is_public_api ? 1.0 : 0.0) +
            0.07 * (is_source ? 1.0 : 0.0);
    }
}

void SaliencyAnalyzer::printTopFiles(int n) {
    // Sort files by saliency score
    std::vector<std::pair<std::string, FileInfo>> sorted_files(file_map_.begin(), file_map_.end());
    std::sort(sorted_files.begin(), sorted_files.end(),
              [](const auto& a, const auto& b) {
                  return a.second.saliency_score > b.second.saliency_score;
              });
    
    std::cout << "\n=== Top " << n << " Most Salient Files ===" << std::endl;
    std::cout << std::string(120, '-') << std::endl;
    printf("%-50s %8s %8s %8s %6s %6s %8s %10s\n",
           "File", "InDeg", "PageRank", "Funcs", "Class", "API", "CallIn", "Saliency");
    std::cout << std::string(120, '-') << std::endl;
    
    for (int i = 0; i < std::min(n, (int)sorted_files.size()); i++) {
        const auto& [file, info] = sorted_files[i];
        printf("%-50s %8d %8.4f %8d %6d %6s %8d %10.4f\n",
               file.c_str(),
               info.in_degree,
               info.pagerank,
               info.function_count,
               info.class_count,
               info.is_public_api ? "YES" : "NO",
               info.call_in_degree,
               info.saliency_score);
    }
}

void SaliencyAnalyzer::generateReport(const std::string& output_file) {
    std::ofstream out(output_file);
    
    // Sort by saliency
    std::vector<std::pair<std::string, FileInfo>> sorted_files(file_map_.begin(), file_map_.end());
    std::sort(sorted_files.begin(), sorted_files.end(),
              [](const auto& a, const auto& b) {
                  return a.second.saliency_score > b.second.saliency_score;
              });
    
    out << "File,InDegree,OutDegree,PageRank,FunctionCount,ClassCount,IsPublicAPI,CallInDegree,CallOutDegree,SaliencyScore\n";
    
    for (const auto& [file, info] : sorted_files) {
        out << file << ","
            << info.in_degree << ","
            << info.out_degree << ","
            << info.pagerank << ","
            << info.function_count << ","
            << info.class_count << ","
            << (info.is_public_api ? "YES" : "NO") << ","
            << info.call_in_degree << ","
            << info.call_out_degree << ","
            << info.saliency_score << "\n";
    }
    
    std::cout << "Report written to: " << output_file << std::endl;
}