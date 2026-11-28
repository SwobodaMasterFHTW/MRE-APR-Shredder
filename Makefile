CXX = g++
CXXFLAGS = -std=c++17 -g -O0 -Wall -Wextra -pthread -Iinclude -Iinclude/manual

all: control manual-control odom-parser scan-parser

control: src/control.cpp include/shared_data.h
	$(CXX) $(CXXFLAGS) src/control.cpp -o control

manual-control: src/manual-control.cpp \
				src/classes/Tastatur.cpp \
				src/classes/Steuerung.cpp \
				include/manual/Tastenstatus.h \
				include/manual/Tastatur.h \
				include/manual/Steuerung.h \
				include/manual/Fahrbefehl.h \
				include/manual/Betriebsmodus.h \
				include/shared_data.h
	$(CXX) $(CXXFLAGS) src/manual-control.cpp \
						src/classes/Tastatur.cpp \
						src/classes/Steuerung.cpp \
						-o manual-control


odom-parser: src/odom-parser.cpp include/shared_data.h
	$(CXX) $(CXXFLAGS) src/odom-parser.cpp -o odom-parser

scan-parser: src/scan-parser.cpp include/shared_data.h
	$(CXX) $(CXXFLAGS) src/scan-parser.cpp -o scan-parser

# test_tools: src/test_tools.cpp include/shared_data.h
# 	$(CXX) $(CXXFLAGS) src/test_tools.cpp -o test_tools

clean:
	rm -f control manual-control odom-parser scan-parser