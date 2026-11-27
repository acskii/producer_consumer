CXX := g++

# Set C++ version and warning outputs
# Flags:
#	-Wall > enables all warnings flags
#   -Wextra > prints additional warnings not covered by -Wall
# 	-g > debugging information
CXXFLAGS := -std=c++17 -Wall -Wextra -g

# List of source files
SRCS := consumer.cpp producer.cpp

# List of object files
OBJS := consumer.o producer.o

# Executable
TARGETS := consumer producer

.DEFAULT_GOAL := all

all: $(TARGETS) 

# Header dependencies
command.o:   command.h tokenizer.h
tokenizer.o: tokenizer.h

# Referenced from: https://www.geeksforgeeks.org/cpp/makefile-in-c-and-its-applications/
# $^ ensures all pre-requisites are met
# To link object files with executable
consumer: consumer.o
	$(CXX) $(CXXFLAGS) -o $@ $^

producer: producer.o
	$(CXX) $(CXXFLAGS) -o $@ $^

# Compile each .cpp into a .o
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

.PHONY: clean
clean: ## Clean up compiled files
	rm -f $(OBJS) $(TARGETS)

.PHONY: reset
reset:
	rm -f /dev/shm/prod_con_shared