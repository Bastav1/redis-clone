CXX = g++
CXXFLAGS = -std=c++17 -Wall -pthread -MMD -MP -O2

SRC_DIR = src
BUILD_DIR = build

SRCS := $(wildcard $(SRC_DIR)/*.cpp)
OBJS := $(patsubst $(SRC_DIR)/%.cpp, $(BUILD_DIR)/%.o, $(SRCS))

ifeq ($(OS),Windows_NT)
    TARGET = my_redis_server.exe
    LDLIBS = -lws2_32
    MKDIR_CMD = if not exist $(BUILD_DIR) mkdir $(BUILD_DIR)
    CLEAN_CMD = if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR) & if exist $(TARGET) del /q $(TARGET)
else
    TARGET = my_redis_server
    LDLIBS =
    MKDIR_CMD = mkdir -p $(BUILD_DIR)
    CLEAN_CMD = rm -rf $(BUILD_DIR) $(TARGET)
endif

all: $(TARGET)

$(BUILD_DIR):
	$(MKDIR_CMD)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(TARGET) $(LDLIBS)

clean:
	$(CLEAN_CMD)

rebuild: clean all

run: all
	./$(TARGET)
