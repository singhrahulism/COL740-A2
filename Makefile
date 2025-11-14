CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2

TARGET = saliency_analyzer
HALSTEAD_TARGET = halstead_analyzer

SOURCES = main.cpp saliency_analyzer.cpp doxygen_parser.cpp
OBJECTS = $(SOURCES:.cpp=.o)
HEADERS = saliency_analyzer.h

.PHONY: all clean

all: $(TARGET) $(HALSTEAD_TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(HALSTEAD_TARGET): halstead.cpp
	$(CXX) $(CXXFLAGS) -o $@ $<

%.o: %.cpp $(HEADERS)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(TARGET) $(HALSTEAD_TARGET) saliency_analyzer
