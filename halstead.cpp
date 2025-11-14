#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <set>
#include <map>
#include <regex>
#include <cmath>
#include <algorithm>
#include <iomanip>

const std::vector<std::string> OPERATORS = {
    // multi-character operators
    "::", "<<", ">>", "<=", ">=", "==", "!=",
    "&&", "||", "++", "--",
    "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=",
    "->", ".*", "->*",
    // single-character operators
    "+", "-", "*", "/", "%",
    "<", ">", "=",
    "&", "|", "^", "~", "!",
    "?", ":", ",", ";", ".",
    "(", ")", "[", "]", "{", "}"
};

// C/C++ keywords that act as operators
const std::set<std::string> OPERATOR_KEYWORDS = {
    "sizeof", "new", "delete", "throw", "return",
    "if", "else", "while", "for", "do", "switch", "case", "break", "continue",
    "try", "catch", "goto"
};

struct HalsteadMetrics {
    int n1;              // distinct operators
    int n2;              // distinct operands
    int N1;              // total operators
    int N2;              // total operands
    int vocabulary;      // n1 + n2
    int length;          // N1 + N2
    double calculated_length; // n1*log2(n1) + n2*log2(n2)
    double volume;       // N * log2(n)
    double difficulty;   // (n1/2) * (N2/n2)
    double effort;       // D * V
    double time;         // E / 18
    double bugs;         // V / 3000
    
    std::set<std::string> unique_operators;
    std::set<std::string> unique_operands;
};

std::string removeComments(const std::string& code) {
    std::string result = code;
    
    // remove single-line comments
    result = std::regex_replace(result, std::regex("//.*?$", std::regex::multiline), "");
    
    // remove multi-line comments
    result = std::regex_replace(result, std::regex("/\\*.*?\\*/", std::regex::multiline), "");
    
    return result;
}

std::string removeStringsAndChars(const std::string& code) {
    std::string result = code;
    
    // remove character literals
    result = std::regex_replace(result, std::regex("'([^'\\\\]|\\\\.)'"), " CHAR_LITERAL ");
    
    // remove string literals
    result = std::regex_replace(result, std::regex("\"([^\"\\\\]|\\\\.)*\""), " STRING_LITERAL ");
    
    return result;
}

void tokenize(const std::string& code, std::vector<std::string>& operators, 
              std::vector<std::string>& operands) {
    size_t pos = 0;
    
    while (pos < code.length()) {
        // skip whitespace
        while (pos < code.length() && std::isspace(code[pos])) {
            pos++;
        }
        
        if (pos >= code.length()) break;
        
        // try to match operator (longest first)
        bool matched = false;
        for (const auto& op : OPERATORS) {
            if (code.substr(pos, op.length()) == op) {
                operators.push_back(op);
                pos += op.length();
                matched = true;
                break;
            }
        }
        
        if (matched) continue;
        
        // try to match identifier
        if (std::isalpha(code[pos]) || code[pos] == '_') {
            size_t start = pos;
            while (pos < code.length() && 
                   (std::isalnum(code[pos]) || code[pos] == '_')) {
                pos++;
            }
            std::string token = code.substr(start, pos - start);
            
            if (OPERATOR_KEYWORDS.count(token)) {
                operators.push_back(token);
            } else {
                operands.push_back(token);
            }
            continue;
        }
        
        // try to match number
        if (std::isdigit(code[pos])) {
            size_t start = pos;
            while (pos < code.length() && 
                   (std::isdigit(code[pos]) || code[pos] == '.' || 
                    code[pos] == 'f' || code[pos] == 'F' || 
                    code[pos] == 'u' || code[pos] == 'U' || 
                    code[pos] == 'l' || code[pos] == 'L' ||
                    code[pos] == 'x' || code[pos] == 'X')) {
                pos++;
            }
            operands.push_back(code.substr(start, pos - start));
            continue;
        }
        
        // skip unknown character
        pos++;
    }
}

HalsteadMetrics calculateHalstead(const std::vector<std::string>& operators,
                                  const std::vector<std::string>& operands) {
    HalsteadMetrics metrics;
    
    // count unique and total
    metrics.unique_operators = std::set<std::string>(operators.begin(), operators.end());
    metrics.unique_operands = std::set<std::string>(operands.begin(), operands.end());
    
    metrics.n1 = metrics.unique_operators.size();
    metrics.n2 = metrics.unique_operands.size();
    metrics.N1 = operators.size();
    metrics.N2 = operands.size();
    
    // handle edge cases
    if (metrics.n1 == 0 || metrics.n2 == 0 || metrics.N1 == 0 || metrics.N2 == 0) {
        metrics.vocabulary = 0;
        metrics.length = 0;
        metrics.calculated_length = 0;
        metrics.volume = 0;
        metrics.difficulty = 0;
        metrics.effort = 0;
        metrics.time = 0;
        metrics.bugs = 0;
        return metrics;
    }
    
    // halstead metrics
    metrics.vocabulary = metrics.n1 + metrics.n2;
    metrics.length = metrics.N1 + metrics.N2;
    
    // calculated program length
    metrics.calculated_length = 0;
    if (metrics.n1 > 0 && metrics.n2 > 0) {
        metrics.calculated_length = metrics.n1 * std::log2(metrics.n1) + 
                                   metrics.n2 * std::log2(metrics.n2);
    }
    
    // Volume = N * log2(n)
    metrics.volume = metrics.length * std::log2(metrics.vocabulary);
    
    // Difficulty = (n1/2) * (N2/n2)
    metrics.difficulty = (metrics.n1 / 2.0) * (metrics.N2 / static_cast<double>(metrics.n2));
    
    // Effort = D * V
    metrics.effort = metrics.difficulty * metrics.volume;
    
    // Time to program in seconds
    metrics.time = metrics.effort / 18.0;
    
    // Delivered bugs
    metrics.bugs = metrics.volume / 3000.0;
    
    return metrics;
}

HalsteadMetrics analyzeFile(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "Error: Cannot open file " << filepath << std::endl;
        return HalsteadMetrics{};
    }
    
    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string code = buffer.str();
    
    // preprocess
    code = removeComments(code);
    code = removeStringsAndChars(code);
    
    // tokenize
    std::vector<std::string> operators, operands;
    tokenize(code, operators, operands);
    
    // calculate metrics
    return calculateHalstead(operators, operands);
}

void printMetrics(const HalsteadMetrics& metrics, const std::string& filepath, bool verbose) {
    std::cout << "\n" << std::string(70, '=') << std::endl;
    std::cout << "Halstead Metrics for: " << filepath << std::endl;
    std::cout << std::string(70, '=') << std::endl;
    
    if (metrics.n1 == 0 || metrics.n2 == 0) {
        std::cout << "Unable to calculate metrics (empty file or no valid tokens)" << std::endl;
        return;
    }
    
    std::cout << "\nBasic Counts:" << std::endl;
    std::cout << "  Distinct Operators (n1):     " << std::setw(6) << metrics.n1 << std::endl;
    std::cout << "  Distinct Operands (n2):      " << std::setw(6) << metrics.n2 << std::endl;
    std::cout << "  Total Operators (N1):        " << std::setw(6) << metrics.N1 << std::endl;
    std::cout << "  Total Operands (N2):         " << std::setw(6) << metrics.N2 << std::endl;
    
    std::cout << "\nDerived Metrics:" << std::endl;
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "  Program Vocabulary (n):      " << std::setw(6) << metrics.vocabulary << std::endl;
    std::cout << "  Program Length (N):          " << std::setw(6) << metrics.length << std::endl;
    std::cout << "  Calculated Length (N^):      " << std::setw(10) << metrics.calculated_length << std::endl;
    std::cout << "  Volume (V):                  " << std::setw(10) << metrics.volume << " bits" << std::endl;
    std::cout << "  Difficulty (D):              " << std::setw(10) << metrics.difficulty << std::endl;
    std::cout << "  Effort (E):                  " << std::setw(10) << metrics.effort << std::endl;
    std::cout << "  Time to Program (T):         " << std::setw(10) << metrics.time 
              << " seconds (" << std::setprecision(1) << (metrics.time / 60.0) << " minutes)" << std::endl;
    std::cout << std::setprecision(4);
    std::cout << "  Delivered Bugs (B):          " << std::setw(10) << metrics.bugs << std::endl;
    
    if (verbose) {
        std::cout << "\nUnique Operators:" << std::endl;
        int i = 1;
        for (const auto& op : metrics.unique_operators) {
            std::cout << "  " << std::setw(2) << i++ << ". '" << op << "'" << std::endl;
        }
        
        std::cout << "\nUnique Operands:" << std::endl;
        i = 1;
        for (const auto& op : metrics.unique_operands) {
            std::cout << "  " << std::setw(2) << i++ << ". " << op << std::endl;
        }
    }
    
    std::cout << std::string(70, '=') << "\n" << std::endl;
}

int main(int argc, char* argv[]) {
    std::string filepath = argv[1];
    bool verbose = false;
    
    for (int i = 2; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "-v" || arg == "--verbose") {
            verbose = true;
        }
    }
    
    HalsteadMetrics metrics = analyzeFile(filepath);
    printMetrics(metrics, filepath, verbose);
    
    return 0;
}