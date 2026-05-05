#!/usr/bin/env bash
#
# Export Pipeline Quality Check Script
# =====================================
#
# This script provides a single entry point for maintainers to verify
# the export pipeline quality, including:
# - Dependency diagnostics
# - Test file verification
# - Build and test execution
#
# Usage:
#   ./check_export_quality.sh [command]
#
# Commands:
#   diagnose  - Check dependencies and test files
#   build     - Configure and build with export tests
#   test      - Run export-specific unit tests
#   all       - Run all checks (diagnose -> build -> test)
#
# Environment Variables:
#   BUILD_DIR     - Build directory (default: build.debug)
#   CMAKE_PREFIX   - CMake prefix path
#   ENABLE_COVERAGE - Enable code coverage (ON/OFF)
#

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/../../.." && pwd)"
BUILD_DIR="${BUILD_DIR:-build.debug}"
ENABLE_COVERAGE="${ENABLE_COVERAGE:-OFF}"

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

print_header() {
    echo -e "${GREEN}========================================${NC}"
    echo -e "${GREEN}$1${NC}"
    echo -e "${GREEN}========================================${NC}"
}

print_success() {
    echo -e "${GREEN}✓ $1${NC}"
}

print_warning() {
    echo -e "${YELLOW}⚠ $1${NC}"
}

print_error() {
    echo -e "${RED}✗ $1${NC}"
}

diagnose_dependencies() {
    print_header "Export Pipeline Dependency Diagnostics"
    echo ""
    
    local errors=0
    local warnings=0
    
    echo "1. Checking required libraries:"
    echo ""
    
    local required_dirs=(
        "au3/libraries/au3-import-export"
        "au3/libraries/au3-wave-track"
        "au3/libraries/au3-mixer"
        "au3/libraries/au3-track"
        "au3/libraries/au3-project"
        "au3/libraries/au3-tags"
        "au3/libraries/au3-preferences"
    )
    
    for dir in "${required_dirs[@]}"; do
        if [ -d "${PROJECT_ROOT}/${dir}" ]; then
            print_success "${dir}"
        else
            print_error "${dir} - MISSING"
            ((errors++))
        fi
    done
    
    echo ""
    echo "2. Checking export test files:"
    echo ""
    
    local test_files=(
        "au3/libraries/au3-import-export/tests/ExportCoordinatorTests.cpp"
        "au3/libraries/au3-import-export/tests/GetAcidizerTagsTests.cpp"
        "au3/libraries/au3-import-export/tests/CMakeLists.txt"
    )
    
    for file in "${test_files[@]}"; do
        if [ -f "${PROJECT_ROOT}/${file}" ]; then
            print_success "${file}"
        else
            print_error "${file} - MISSING"
            ((errors++))
        fi
    done
    
    echo ""
    echo "3. Checking CMake configuration:"
    echo ""
    
    local au3_cmake="${PROJECT_ROOT}/au3/libraries/au3-import-export/CMakeLists.txt"
    if grep -q "MUSE_ENABLE_UNIT_TESTS.*add_subdirectory.*tests" "${au3_cmake}" 2>/dev/null; then
        print_success "au3-import-export: tests enabled in CMakeLists.txt"
    else
        print_warning "au3-import-export: may need manual check"
        ((warnings++))
    fi
    
    local cmake_tests="${PROJECT_ROOT}/au3/libraries/au3-import-export/tests/CMakeLists.txt"
    if [ -f "${cmake_tests}" ]; then
        if grep -q "ExportCoordinatorTests" "${cmake_tests}"; then
            print_success "ExportCoordinatorTests in CMakeLists.txt"
        else
            print_warning "ExportCoordinatorTests not explicitly listed (may be in original)"
        fi
        
        if grep -q "GetAcidizerTagsTests" "${cmake_tests}"; then
            print_success "GetAcidizerTagsTests in CMakeLists.txt"
        else
            print_warning "GetAcidizerTagsTests not explicitly listed"
        fi
    fi
    
    echo ""
    echo "4. Checking CI workflow:"
    echo ""
    
    local ci_workflow="${PROJECT_ROOT}/.github/workflows/au4_check_export_quality.yml"
    if [ -f "${ci_workflow}" ]; then
        print_success "Export quality CI workflow exists"
        
        if grep -q "ExportUtilsTests\|ExportTaskBuilderTests\|ExportScenarioTests" "${ci_workflow}"; then
            print_success "CI workflow references export tests"
        else
            print_warning "CI workflow may not reference specific export tests"
            ((warnings++))
        fi
    else
        print_warning "Export quality CI workflow not found"
        ((warnings++))
    fi
    
    echo ""
    echo "5. Checking test coverage:"
    echo ""
    
    local test_scenarios=(
        "File overwrite/backup"
        "Normal export"
        "Selection export"
        "Label export"
        "Track export"
        "FileProcessor"
        "SettingsGenerator"
        "ExportFileSettings"
    )
    
    for scenario in "${test_scenarios[@]}"; do
        if grep -r "${scenario}" "${PROJECT_ROOT}/au3/libraries/au3-import-export/tests/" 2>/dev/null | head -1 | grep -q .; then
            print_success "${scenario}"
        else
            print_warning "${scenario} - May be covered under different name"
            ((warnings++))
        fi
    done
    
    echo ""
    print_header "Diagnostics Summary"
    echo ""
    if [ ${errors} -eq 0 ] && [ ${warnings} -eq 0 ]; then
        print_success "All checks passed!"
    elif [ ${errors} -eq 0 ]; then
        print_warning "${warnings} warning(s), but no errors"
    else
        print_error "${errors} error(s) and ${warnings} warning(s) found"
        return 1
    fi
    
    return 0
}

configure_build() {
    print_header "Configuring Build"
    echo ""
    
    cd "${PROJECT_ROOT}"
    
    mkdir -p "${BUILD_DIR}"
    cd "${BUILD_DIR}"
    
    local cmake_args=(
        "-DCMAKE_BUILD_TYPE=Debug"
        "-DMUSE_ENABLE_UNIT_TESTS=ON"
        "-DBUILD_CONFIGURATION=UTEST"
    )
    
    if [ "${ENABLE_COVERAGE}" = "ON" ]; then
        cmake_args+=("-DBUILD_ENABLE_CODE_COVERAGE=ON")
    fi
    
    if [ -n "${CMAKE_PREFIX:-}" ]; then
        cmake_args+=("-DCMAKE_PREFIX_PATH=${CMAKE_PREFIX}")
    fi
    
    echo "CMake arguments: ${cmake_args[*]}"
    echo ""
    
    cmake "${cmake_args[@]}" ..
    
    print_success "Configuration complete"
}

build_project() {
    print_header "Building Project"
    echo ""
    
    cd "${PROJECT_ROOT}/${BUILD_DIR}"
    
    local num_cores
    if command -v nproc >/dev/null 2>&1; then
        num_cores=$(nproc)
    elif command -v sysctl >/dev/null 2>&1; then
        num_cores=$(sysctl -n hw.ncpu)
    else
        num_cores=4
    fi
    
    echo "Building with ${num_cores} cores..."
    echo ""
    
    if [ -f "Makefile" ]; then
        make -j"${num_cores}"
    elif [ -f "build.ninja" ]; then
        ninja -j"${num_cores}"
    else
        cmake --build . -j"${num_cores}"
    fi
    
    print_success "Build complete"
}

run_tests() {
    print_header "Running Export Tests"
    echo ""
    
    cd "${PROJECT_ROOT}/${BUILD_DIR}"
    
    local test_exe="au3-import-export_tests"
    
    if [ -f "./${test_exe}" ]; then
        print_success "Found test executable: ${test_exe}"
        echo ""
        
        if command -v ctest >/dev/null 2>&1; then
            echo "Running via CTest..."
            echo ""
            ctest -V -R "au3-import-export"
        else
            echo "Running directly..."
            echo ""
            "./${test_exe}"
        fi
    else
        print_warning "Test executable not found: ${test_exe}"
        echo "Looking for other export-related tests..."
        
        if command -v ctest >/dev/null 2>&1; then
            ctest -V -R "[Ee]xport"
        else
            print_error "Cannot run tests - no test executable or ctest found"
            return 1
        fi
    fi
    
    print_success "Tests complete"
}

show_help() {
    cat <<EOF
Export Pipeline Quality Check Script

Usage: $0 [command]

Commands:
  diagnose  - Check dependencies and test files
  build     - Configure and build with export tests
  test      - Run export-specific unit tests
  all       - Run all checks (diagnose -> build -> test)
  help      - Show this help message

Environment Variables:
  BUILD_DIR       - Build directory (default: build.debug)
  CMAKE_PREFIX    - CMake prefix path for dependencies
  ENABLE_COVERAGE - Enable code coverage (ON/OFF, default: OFF)

Examples:
  $0 diagnose
  $0 all
  BUILD_DIR=my_build $0 all
  ENABLE_COVERAGE=ON $0 all
EOF
}

main() {
    local cmd="${1:-all}"
    
    case "${cmd}" in
        diagnose)
            diagnose_dependencies
            ;;
        build)
            configure_build
            build_project
            ;;
        test)
            run_tests
            ;;
        all)
            diagnose_dependencies
            configure_build
            build_project
            run_tests
            ;;
        help|-h|--help)
            show_help
            ;;
        *)
            print_error "Unknown command: ${cmd}"
            echo ""
            show_help
            exit 1
            ;;
    esac
    
    echo ""
    print_header "Quality Check Complete"
}

main "$@"
