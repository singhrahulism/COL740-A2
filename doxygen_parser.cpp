#include "saliency_analyzer.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <regex>

namespace fs = std::filesystem;

DoxygenParser::DoxygenParser(const std::string& xml_dir, const std::string& repo_root) : xml_dir_(xml_dir), repo_root_(repo_root) {}

void DoxygenParser::parse() {
    parseIndexXML();
    std::cout << "  Parsed " << function_counts_.size() << " files from Doxygen XML" << std::endl;
}

void DoxygenParser::parseIndexXML() {
    std::string index_file = xml_dir_ + "/index.xml";
    std::ifstream file(index_file);
    
    if (!file.is_open()) {
        std::cerr << "  Warning: Could not open " << index_file << std::endl;
        return;
    }
    
    std::string content((std::istreambuf_iterator<char>(file)),
                        std::istreambuf_iterator<char>());
    
    std::regex compound_regex(R"###(<compound refid="([^"]+)" kind="file">)###");
    std::sregex_iterator iter(content.begin(), content.end(), compound_regex);
    std::sregex_iterator end;
    
    while (iter != end) {
        std::string refid = (*iter)[1].str();
        parseCompoundXML(refid);
        ++iter;
    }
}

void DoxygenParser::parseCompoundXML(const std::string& refid) {
    std::string xml_file = xml_dir_ + "/" + refid + ".xml";
    std::ifstream file(xml_file);
    
    if (!file.is_open()) {
        return;
    }
    
    std::string content((std::istreambuf_iterator<char>(file)),
                        std::istreambuf_iterator<char>());
    
    std::regex location_regex(R"###(<location file="([^"]+)")###");
    std::smatch location_match;
    std::string filepath;
    
    if (std::regex_search(content, location_match, location_regex)) {
        filepath = location_match[1].str();
        if (!repo_root_.empty()) {
            std::string root = repo_root_;
            if (!root.empty() && root.back() == '/') root.pop_back();
            size_t pos = filepath.find(root);
            if (pos != std::string::npos) {
                filepath = filepath.substr(pos + root.size());
                if (!filepath.empty() && (filepath[0] == '/' || filepath[0] == '\\')) {
                    filepath = filepath.substr(1);
                }
            }
        }
        
        const char* anchors[] = {"include/", "db/", "table/", "util/", "port/", "helpers/"};
        bool anchored = false;
        for (const char* anchor : anchors) {
            size_t p = filepath.find(anchor);
            if (p != std::string::npos) {
                filepath = filepath.substr(p);
                anchored = true;
                break;
            }
        }
        if (!anchored) {
            size_t slash = filepath.find_last_of('/');
            if (slash != std::string::npos) filepath = filepath.substr(slash + 1);
        }
    } else {
        return;
    }
    
    refid_to_filepath_[refid] = filepath;
    
    std::regex memberdef_regex(R"(<memberdef kind="function")");
    int func_count = 0;
    auto func_begin = std::sregex_iterator(content.begin(), content.end(), memberdef_regex);
    auto func_end = std::sregex_iterator();
    func_count = std::distance(func_begin, func_end);
    
    if (func_count > 0) {
        function_counts_[filepath] = func_count;
    }
    
    std::regex class_regex(R"(<innerclass)");
    int class_count = 0;
    auto class_begin = std::sregex_iterator(content.begin(), content.end(), class_regex);
    auto class_end = std::sregex_iterator();
    class_count = std::distance(class_begin, class_end);
    
    if (class_count > 0) {
        class_counts_[filepath] = class_count;
    }
    
    std::regex references_regex(R"###(<references[^>]*refid="([^"]+)")###");
    std::sregex_iterator ref_iter(content.begin(), content.end(), references_regex);
    std::sregex_iterator ref_end;
    
    std::set<std::string> called_files;
    while (ref_iter != ref_end) {
        std::string ref_refid = (*ref_iter)[1].str();
        
        auto it = refid_to_filepath_.find(ref_refid);
        if (it != refid_to_filepath_.end()) {
            called_files.insert(it->second);
        } else {
            std::string callee_xml = xml_dir_ + "/" + ref_refid + ".xml";
            std::ifstream callee_file(callee_xml);
            if (callee_file.is_open()) {
                std::string callee_content((std::istreambuf_iterator<char>(callee_file)), std::istreambuf_iterator<char>());
                std::smatch callee_loc;
                if (std::regex_search(callee_content, callee_loc, location_regex)) {
                    std::string callee_path = callee_loc[1].str();
                    if (!repo_root_.empty()) {
                        std::string root = repo_root_;
                        if (!root.empty() && root.back() == '/') root.pop_back();
                        size_t pos = callee_path.find(root);
                        if (pos != std::string::npos) {
                            callee_path = callee_path.substr(pos + root.size());
                            if (!callee_path.empty() && (callee_path[0] == '/' || callee_path[0] == '\\')) callee_path = callee_path.substr(1);
                        }
                    }
                    const char* anchors2[] = {"include/", "db/", "table/", "util/", "port/", "helpers/"};
                    bool anchored2 = false;
                    for (const char* anchor : anchors2) {
                        size_t p = callee_path.find(anchor);
                        if (p != std::string::npos) { callee_path = callee_path.substr(p); anchored2 = true; break; }
                    }
                    if (!anchored2) {
                        size_t slash = callee_path.find_last_of('/');
                        if (slash != std::string::npos) callee_path = callee_path.substr(slash + 1);
                    }
                    refid_to_filepath_[ref_refid] = callee_path;
                    called_files.insert(callee_path);
                }
            }
        }
        ++ref_iter;
    }
    
    if (!called_files.empty()) {
        call_graph_[filepath] = called_files;
    }
}

std::string DoxygenParser::extractFilePath(const std::string& xml_content) {
    std::regex location_regex(R"###(<location file="([^"]+)")###");
    std::smatch match;
    
    if (std::regex_search(xml_content, match, location_regex)) {
        return match[1].str();
    }
    
    return "";
}