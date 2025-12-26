# Makefile for NatTypeTester
# Simple wrapper around CMake for Linux/WSL builds

.PHONY: all build-release build-debug clean test help configure-release configure-debug install

# Default target
all: build-release

# Build Release version
build-release: configure-release
	@echo "Building Release version..."
	@cmake --build build-linux --config Release -j

# Build Debug version  
build-debug: configure-debug
	@echo "Building Debug version..."
	@cmake --build build-linux-debug --config Debug -j

# Configure Release
configure-release:
	@echo "Configuring Release build..."
	@mkdir -p build-linux
	@cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -G "Unix Makefiles"

# Configure Debug
configure-debug:
	@echo "Configuring Debug build..."
	@mkdir -p build-linux-debug
	@cmake -S . -B build-linux-debug -DCMAKE_BUILD_TYPE=Debug -G "Unix Makefiles"

# Clean build directories
clean:
	@echo "Cleaning build directories..."
	@rm -rf build-linux build-linux-debug build-linux-wsl
	@rm -f NatTypeTester
	@echo "Clean complete!"

# Test the binary
test: build-release
	@echo "Testing NatTypeTester..."
	@./build-linux/NatTypeTester --help

# Run the program (client mode)
run: build-release
	@echo "Running NatTypeTester (client mode)..."
	@./build-linux/NatTypeTester

# Run in server mode
run-server: build-release
	@echo "Running NatTypeTester (server mode)..."
	@./build-linux/NatTypeTester -d --local-ips 127.0.0.1

# Install (copy to system)
install: build-release
	@echo "Installing NatTypeTester..."
	@sudo cmake --install build-linux

# Help target
help:
	@echo "NatTypeTester Makefile Targets:"
	@echo ""
	@echo "  make                 - Build Release version (default)"
	@echo "  make build-release   - Build Release version"
	@echo "  make build-debug     - Build Debug version"
	@echo "  make clean           - Clean all build directories"
	@echo "  make test            - Build and test"
	@echo "  make run             - Build and run (client mode)"
	@echo "  make run-server      - Build and run (server mode)"
	@echo "  make install         - Build and install to system"
	@echo "  make help            - Show this help message"
	@echo ""
	@echo "Environment Variables:"
	@echo "  CXX                  - C++ compiler (default: g++)"
	@echo "  CMAKE_BUILD_TYPE     - Build type (Release/Debug)"
	@echo ""
	@echo "Examples:"
	@echo "  make                       # Build Release"
	@echo "  make build-debug           # Build Debug"
	@echo "  make clean && make         # Clean rebuild"
	@echo "  make test                  # Build and test"
	@echo "  CXX=clang++ make          # Use clang++"
	@echo ""
	@echo "For WSL on Windows, run:"
	@echo "  wsl -- make"
	@echo ""
