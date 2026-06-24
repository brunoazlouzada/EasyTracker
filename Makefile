CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -pedantic
LDLIBS := -lsqlite3 -lcurl -lssl -lcrypto -pthread

TARGET := easytracker
SRC := src/main.cpp
HEADERS := src/app.hpp src/models.hpp

.PHONY: all clean install-user

all: $(TARGET)

$(TARGET): $(SRC) $(HEADERS)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(TARGET) $(LDLIBS)

clean:
	rm -f $(TARGET)

install-user: $(TARGET)
	mkdir -p $(HOME)/.local/bin
	cp $(TARGET) $(HOME)/.local/bin/easytracker
	@echo "Instalado em $(HOME)/.local/bin/easytracker"
