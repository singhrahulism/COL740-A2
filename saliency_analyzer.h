#ifndef SALIENCY_ANALYZER_H
#define SALIENCY_ANALYZER_H

#include <string>
#include <vector>
#include <map>
#include <set>
#include <memory>

struct FileInfo {
    std::string filepath;
    std::string filename;
    int in_degree = 0;
    int out_degree = 0;
    double pagerank = 0.0;
    bool is_public_api = false;
    int function_count = 0;
    int class_count = 0;
    int call_in_degree = 0;
    int call_out_degree = 0;
    double saliency_score = 0.0;
    
    std::set<std::string> includes;
    std::set<std::string> included_by;
};

struct RepoConfig {
    std::string name;
    std::string path;
    std::vector<std::string> include_paths;
    std::vector<std::string> input_dirs;
};

class SaliencyAnalyzer {
public:
    SaliencyAnalyzer(const std::string& repo_path);
    
    void analyze();
    
    void buildDependencyGraph();
    void detectPublicAPIs();
    void parseDoxygen(const std::string& xml_path);
    void calculatePageRank(int iterations = 20, double damping = 0.85);
    void calculateSaliencyScores();
    void generateReport(const std::string& output_file);
    void printTopFiles(int n = 20);
    
    const std::map<std::string, FileInfo>& getFileInfoMap() const { return file_map_; }
    
private:
    std::string repo_path_;
    std::map<std::string, FileInfo> file_map_;
    std::vector<std::string> public_api_dirs_;
    
    void parseIncludesFromFile(const std::string& filepath);
    void normalizeFilePath(std::string& path);
    std::vector<std::string> findSourceFiles(const std::string& dir);
    bool isHeaderFile(const std::string& filepath);
    bool isInPublicAPI(const std::string& filepath);
};
class DoxygenParser {
public:
    DoxygenParser(const std::string& xml_dir, const std::string& repo_root);
    
    void parse();
    
    std::map<std::string, int> getFunctionCounts() const { return function_counts_; }
    std::map<std::string, int> getClassCounts() const { return class_counts_; }
    std::map<std::string, std::set<std::string>> getCallGraph() const { return call_graph_; }
    
private:
    std::string xml_dir_;
    std::string repo_root_;
    std::map<std::string, int> function_counts_;
    std::map<std::string, int> class_counts_;
    std::map<std::string, std::set<std::string>> call_graph_;
    std::map<std::string, std::string> refid_to_filepath_;
    
    void parseIndexXML();
    void parseCompoundXML(const std::string& refid);
    std::string extractFilePath(const std::string& xml_content);
    std::string toRepoRelative(const std::string& absolute_or_mixed_path) const;
};

#endif // SALIENCY_ANALYZER_H