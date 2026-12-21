CXX = g++
CXXFLAGS = -std=c++17 -O3 -pthread

all: larpfetch larpfetch-showcase

larpfetch: FileName.cpp
	$(CXX) $(CXXFLAGS) FileName.cpp -o larpfetch

larpfetch-showcase: showcase.cpp
	$(CXX) $(CXXFLAGS) showcase.cpp -o larpfetch-showcase

install: larpfetch
	./larpfetch --install