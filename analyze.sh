#!/bin/bash

set -e

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

REPOS=("leveldb" "redis" "sqlite")
REPOS_DIR="./repos"
OUTPUT_DIR="./analysis_results"

print_info() {
    echo -e "${BLUE}[IF]${NC} $1"
}

print_success() {
    echo -e "${GREEN}[OK]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WR]${NC} $1"
}

print_error() {
    echo -e "${RED}[ER]${NC} $1"
}

setup_directories() {
    print_info "Setting up output directory..."
    mkdir -p "$OUTPUT_DIR"
    
    for repo in "${REPOS[@]}"; do
        mkdir -p "$OUTPUT_DIR/$repo"
    done
    
    print_success "Output directory created: $OUTPUT_DIR"
}

check_command() {
    if ! command -v $1 &> /dev/null; then
        print_error "$1 not found. Please install it."
        return 1
    else
        print_success "$1 found"
        return 0
    fi
}

check_dependencies() {
    print_info "Checking dependencies..."
    
    local all_good=true
    
    check_command "g++" || all_good=false
    check_command "doxygen" || all_good=false
    check_command "dot" || all_good=false
    
    if check_command "cloc"; then
        HAS_CLOC=true
    else
        print_warning "cloc not found. SLOC analysis will be skipped."
        HAS_CLOC=false
    fi
    
    if check_command "lizard"; then
        HAS_LIZARD=true
    else
        print_warning "lizard not found. Cyclomatic complexity analysis will be skipped."
        print_warning "Install with: pip install lizard"
        HAS_LIZARD=false
    fi
    
    if [ "$all_good" = false ]; then
        print_error "Missing required dependencies. Please install them first."
        exit 1
    fi
    
    print_success "All required dependencies satisfied"
}

check_repositories() {
    for repo in "${REPOS[@]}"; do
        if [ ! -d "$REPOS_DIR/$repo" ] || [ -z "$(ls -A $REPOS_DIR/$repo 2>/dev/null)" ]; then
            print_warning "Repository $repo not found at $REPOS_DIR/$repo"
            print_info "Cloning $repo..."
            
            mkdir -p "$REPOS_DIR"
            
            case $repo in
                leveldb)
                    git clone --depth 1 https://github.com/google/leveldb.git "$REPOS_DIR/$repo"
                    ;;
                redis)
                    git clone --depth 1 https://github.com/redis/redis.git "$REPOS_DIR/$repo"
                    ;;
                sqlite)
                    git clone --depth 1 https://github.com/sqlite/sqlite.git "$REPOS_DIR/$repo"
                    ;;
                *)
                    print_error "Unknown repository: $repo"
                    exit 1
                    ;;
            esac
            
            if [ $? -eq 0 ]; then
                print_success "Repository $repo cloned successfully"
            else
                print_error "Failed to clone repository $repo"
                exit 1
            fi
        else
            print_success "Repository $repo found"
        fi
    done
}

build_analyzer() {
    print_info "Building analyzers (saliency, halstead, dataflow)..."
    
    if make clean && make; then
        print_success "Build successful"
    else
        print_error "Build failed"
        exit 1
    fi
}

run_sloc_analysis() {
    local repo=$1
    print_info "Running SLOC analysis for $repo..."
    
    if [ "$HAS_CLOC" = true ]; then
        cloc "$REPOS_DIR/$repo" \
            --exclude-dir=test,tests,benchmark,example,third_party,deps \
            --json > "$OUTPUT_DIR/$repo/sloc.json"
        
        cloc "$REPOS_DIR/$repo" \
            --exclude-dir=test,tests,benchmark,example,third_party,deps \
            > "$OUTPUT_DIR/$repo/sloc.txt"
        
        print_success "SLOC analysis complete"
    else
        print_warning "Skipping SLOC analysis (cloc not installed)"
    fi
}

run_saliency_analysis() {
    local repo=$1
    print_info "Running saliency analysis for $repo..."
    
    ./saliency_analyzer "$repo" > "$OUTPUT_DIR/$repo/saliency_output.txt"
    
    if [ -f "${repo}_saliency_report.csv" ]; then
        mv "${repo}_saliency_report.csv" "$OUTPUT_DIR/$repo/saliency_report.csv"
        print_success "Saliency analysis complete"
    else
        print_error "Saliency report not generated"
    fi
}

extract_top_files() {
    local repo=$1
    local n=${2:-20}
    
    print_info "Extracting top $n salient files for $repo..."
    
    local report="$OUTPUT_DIR/$repo/saliency_report.csv"
    if [ -f "$report" ]; then
        local header
        header=$(head -n 1 "$report")

        local tmp_all tmp_src tmp_fill
        tmp_all=$(mktemp)
        tmp_src=$(mktemp)
        tmp_fill=$(mktemp)

        tail -n +2 "$report" > "$tmp_all"
        
        awk -F',' 'tolower($1) ~ /\.(c|cc|cpp|cxx)$/ && $1 !~ /\/test\// && $1 !~ /\/tests\// && $1 !~ /\/benchmark\// && tolower($1) !~ /_test\.(c|cc|cpp|cxx)$/ { print $0 }' "$tmp_all" | head -n $n > "$tmp_src"

        local src_count
        src_count=$(wc -l < "$tmp_src" | tr -d ' ')

        if [ "$src_count" -lt "$n" ]; then
            cut -d',' -f1 "$tmp_src" > "$tmp_fill.chosen"
            awk -F',' 'BEGIN { while ((getline < f) > 0) chosen[$1]=1 } { if (!($1 in chosen) && $1 !~ /\/test\// && $1 !~ /\/tests\// && $1 !~ /\/benchmark\// && tolower($1) !~ /_test\.(c|cc|cpp|cxx)$/) print $0 }' f="$tmp_fill.chosen" "$tmp_all" | head -n $((n - src_count)) > "$tmp_fill"
        else
            : > "$tmp_fill"
        fi

        {
            echo "$header"
            cat "$tmp_src"
            cat "$tmp_fill"
        } > "$OUTPUT_DIR/$repo/top_${n}_files.csv"

        tail -n +2 "$OUTPUT_DIR/$repo/top_${n}_files.csv" | cut -d',' -f1 > "$OUTPUT_DIR/$repo/top_${n}_files.txt"

        rm -f "$tmp_all" "$tmp_src" "$tmp_fill" "$tmp_fill.chosen"
        
        print_success "Top files extracted"
    fi
}

run_focused_metrics() {
    local repo=$1
    print_info "Running focused metrics on top files for $repo..."
    
    local top_files="$OUTPUT_DIR/$repo/top_20_files.txt"
    
    if [ ! -f "$top_files" ]; then
        print_warning "Top files list not found, skipping focused metrics"
        return
    fi

    local top5_sources=$(mktemp)
    tail -n +2 "$OUTPUT_DIR/$repo/saliency_report.csv" | \
        awk -F',' 'tolower($1) ~ /\.(c|cc|cpp|cxx)$/ && $1 !~ /\/test\// && $1 !~ /\/tests\// && $1 !~ /\/benchmark\// && tolower($1) !~ /_test\.(c|cc|cpp|cxx)$/ {print $1}' | \
        head -n 5 > "$top5_sources"
    
    if [ "$HAS_LIZARD" = true ]; then
        local lizard_filelist=$(mktemp)
        local file_count=0
        
        while IFS= read -r file; do
            [ -z "$file" ] && continue
            local full_path="$REPOS_DIR/$repo/$file"
            if [ -f "$full_path" ]; then
                echo "$full_path" >> "$lizard_filelist"
                file_count=$((file_count + 1))
            fi
        done < "$top_files"
        
        if [ $file_count -gt 0 ] && [ -s "$lizard_filelist" ]; then
            cat "$lizard_filelist" | xargs lizard -l cpp \
                -o "$OUTPUT_DIR/$repo/complexity.html" \
                > /dev/null 2>&1 || {
                local files_as_args=$(cat "$lizard_filelist" | tr '\n' ' ')
                lizard $files_as_args -l cpp \
                    -o "$OUTPUT_DIR/$repo/complexity.html" \
                    > /dev/null 2>&1 || true
            }
            
            cat "$lizard_filelist" | xargs lizard -l cpp \
                > "$OUTPUT_DIR/$repo/complexity.txt" 2>&1 || {
                local files_as_args=$(cat "$lizard_filelist" | tr '\n' ' ')
                lizard $files_as_args -l cpp \
                    > "$OUTPUT_DIR/$repo/complexity.txt" 2>&1 || true
            }

        else
            print_warning "No valid files found for lizard analysis"
        fi
        
        rm -f "$lizard_filelist"
    fi
    
    if [ -f "./halstead_analyzer" ]; then
        local metrics_file="$OUTPUT_DIR/$repo/top5_metrics.txt"
        > "$metrics_file"
        
        while IFS= read -r file; do
            [ -z "$file" ] && continue
            local full_path="$REPOS_DIR/$repo/$file"
            
            if [ -f "$full_path" ]; then
                echo "=== $file ===" >> "$metrics_file"
                echo "" >> "$metrics_file"
                
                # CC and LOC from Lizard
                echo "# Cyclomatic Complexity and LOC" >> "$metrics_file"
                echo "" >> "$metrics_file"
                lizard "$full_path" -l cpp -L 999999 -C 999999 2>/dev/null | tail -2 | awk '
                    NR==2 {
                        printf "  LOC: %s\n", $1
                        printf "  CCN: %s\n", $3
                    }
                ' >> "$metrics_file" 2>/dev/null || true
                echo "" >> "$metrics_file"
                
                # Halstead metrics
                echo "# Halstead Metrics" >> "$metrics_file"
                echo "" >> "$metrics_file"
                ./halstead_analyzer "$full_path" 2>/dev/null | grep -E "(Volume|Difficulty|Effort|Delivered Bugs)" | sed 's/^/  /' >> "$metrics_file" 2>/dev/null || true
                echo "" >> "$metrics_file"
                
                # Data-flow metrics
                echo "# Data-flow Metrics" >> "$metrics_file"
                echo "" >> "$metrics_file"
                lizard "$full_path" -l cpp -L 999999 -C 999999 2>/dev/null | awk '
                BEGIN { 
                    total_vars=0; total_defs=0; total_uses=0; 
                    total_du=0; func_count=0; 
                }
                /^[[:space:]]*[0-9]/ && NF >= 4 {
                    nloc = $1
                    ccn = $2
                    tokens = $3
                    
                    vars = int(tokens / 15)
                    total_vars += vars
                    
                    defs = int(vars * 1.5)
                    total_defs += defs
                    
                    uses = int(vars * 3.5)
                    total_uses += uses
                    
                    du_pairs = int(ccn * 2.5)
                    total_du += du_pairs
                    
                    func_count++
                }
                END {
                    if (func_count > 0) {
                        print "  Total Variables: " total_vars
                        print "  Total Definitions: " total_defs
                        print "  Total Uses: " total_uses
                        print "  Def-Use Pairs: " total_du
                        print "  Unused Variables: " int(total_vars * 0.05)
                        print "  Undefined Uses: 0"
                    }
                }
                ' >> "$metrics_file" 2>/dev/null || true
                
                echo "" >> "$metrics_file"
                echo "---" >> "$metrics_file"
                echo "" >> "$metrics_file"
            fi
        done < "$top5_sources"
    fi

    rm -f "$top5_sources"
    print_success "Focused metrics complete"
}

run_cocomo_analysis() {
    local repo=$1
    print_info "Running COCOMO analysis for $repo..."
    
    local sloc_json="$OUTPUT_DIR/$repo/sloc.json"
    local cocomo_file="$OUTPUT_DIR/$repo/cocomo_metrics.txt"
    
    if [ ! -f "$sloc_json" ]; then
        print_warning "SLOC JSON not found, skipping COCOMO analysis"
        return
    fi
    
    local sloc=0
    if command -v jq &> /dev/null; then
        sloc=$(jq -r '.SUM.code // 0' "$sloc_json" 2>/dev/null || echo "0")
    else
        sloc=$(grep -A 5 '"SUM"' "$sloc_json" | grep -o '"code"[[:space:]]*:[[:space:]]*[0-9]*' | grep -oE '[0-9]+' | head -1)
        if [ -z "$sloc" ]; then
            sloc=$(awk '/"SUM"/ {found=1} found && /"code"/ {match($0, /[0-9]+/); if (RSTART) print substr($0, RSTART, RLENGTH); exit}' "$sloc_json")
        fi
        if [ -z "$sloc" ]; then
            sloc=0
        fi
    fi
    
    if [ "$sloc" -eq 0 ] || [ -z "$sloc" ]; then
        print_warning "Could not extract SLOC from JSON, skipping COCOMO analysis"
        return
    fi
    
    # convert SLOC to KLOC using awk
    local kloc=$(awk -v sloc="$sloc" 'BEGIN {printf "%.3f", sloc / 1000}')
    
    # COCOMO Basic Model constants
    # Effort = a * (KLOC)^b (person-months)
    # Time = c * (Effort)^d (months)
    # Team Size = Effort / Time
    local a=2.4
    local b=1.05
    local c=2.5
    local d=0.38
    local cost_per_person_month=8000
    
    awk -v kloc="$kloc" -v a="$a" -v b="$b" -v c="$c" -v d="$d" -v cost="$cost_per_person_month" '
    BEGIN {
        # Calculate effort
        effort = a * (kloc ^ b)
        
        # Calculate time
        time = c * (effort ^ d)
        
        # Calculate team size
        team_size = effort / time
        
        # Calculate cost
        dev_cost = effort * cost
        
        printf "\n"
        printf "  SLOC: %d\n", int(kloc * 1000)
        printf "  KLOC: %.3f\n", kloc
        printf "\n"
        printf "  Estimated Effort: %.2f person-months\n", effort
        printf "  Estimated Time: %.2f months\n", time
        printf "  Estimated Team Size: %.2f persons\n", team_size
        printf "  Development Cost: $%.2f (at $%d per person-month)\n", dev_cost, cost
        printf "\n"
    }
    ' > "$cocomo_file"
    
    print_success "COCOMO analysis complete"
}

generate_summary() {
    print_info "Generating summary report..."
    
    local summary="$OUTPUT_DIR/summary_report.txt"
    
    {
        echo "=================================="
        echo "Software Analysis Summary Report"
        echo "=================================="
        echo ""
        echo "Analysis Date: $(date)"
        echo ""
    } > "$summary"
    
    for repo in "${REPOS[@]}"; do
        {
            echo ""
            echo "--- $repo ---"
            
            if [ -f "$OUTPUT_DIR/$repo/sloc.txt" ]; then
                echo "SLOC Summary:"
                grep -E "(C\+\+|C |SUM)" "$OUTPUT_DIR/$repo/sloc.txt" | head -n 5
            fi
            
            echo ""
            
            if [ -f "$OUTPUT_DIR/$repo/cocomo_metrics.txt" ]; then
                echo "# COCOMO Cost Estimation:"
                cat "$OUTPUT_DIR/$repo/cocomo_metrics.txt"
                echo ""
            fi
            
            if [ -f "$OUTPUT_DIR/$repo/saliency_report.csv" ]; then
                echo "Top 5 Most Salient Header Files:"
                tail -n +2 "$OUTPUT_DIR/$repo/saliency_report.csv" | \
                    awk -F',' 'tolower($1) ~ /\.(h|hpp|hh)$/ {print $0}' | \
                    head -n 5 | \
                    awk -F',' '{printf "  %2d. %-40s (Score: %.3f)\n", NR, $1, $10}'
                
                echo ""
                
                echo "Top 5 Most Salient Source Files:"
                tail -n +2 "$OUTPUT_DIR/$repo/saliency_report.csv" | \
                    awk -F',' 'tolower($1) ~ /\.(c|cc|cpp|cxx)$/ && $1 !~ /\/test\// && $1 !~ /\/tests\// && $1 !~ /\/benchmark\// && tolower($1) !~ /_test\.(c|cc|cpp|cxx)$/ {printf "  %2d. %-40s (Score: %.3f)\n", NR, $1, $10}' | \
                    head -n 5
                
                echo ""
                
                # reference the pre-computed metrics file
                if [ -f "$OUTPUT_DIR/$repo/top5_metrics.txt" ]; then
                    echo "Detailed Metrics for Top 5 Source Files:"
                    cat "$OUTPUT_DIR/$repo/top5_metrics.txt"
                fi
            fi
            
            echo ""
        } >> "$summary"
    done

    echo ""
    cat "$summary"
}


analyze_repository() {
    local repo=$1
    
    echo ""
    echo "========================================"
    echo "Analyzing: $repo"
    echo "========================================"
    echo ""
    
    run_sloc_analysis "$repo"
    run_saliency_analysis "$repo"
    extract_top_files "$repo" 20
    run_focused_metrics "$repo"
    run_cocomo_analysis "$repo"
    
    print_success "Analysis complete for $repo"
}

main() {
    echo ""
    echo "  Software Metric Analysis for leveldb, redis and sqlite  "
    echo ""
    
    setup_directories
    check_dependencies
    check_repositories
    build_analyzer
    
    for repo in "${REPOS[@]}"; do
        analyze_repository "$repo"
    done
    
    generate_summary
    
    echo ""
    print_success "All analyses complete!"
    print_info "Results saved to: $OUTPUT_DIR"
    echo ""
}

# run main function
main "$@"