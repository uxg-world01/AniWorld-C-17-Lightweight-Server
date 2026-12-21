CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -pthread
LDFLAGS := -pthread -lcurl

SERVER_BIN := backend/aniworld_server
SERVER_SRC := backend/server.cpp

.PHONY: all backend frontend build run clean

all: build

backend: $(SERVER_BIN)

$(SERVER_BIN): $(SERVER_SRC)
	$(CXX) $(CXXFLAGS) -o $(SERVER_BIN) $(SERVER_SRC) $(LDFLAGS)
	@echo "Built lightweight C++ backend: $(SERVER_BIN)"
	@ls -lh $(SERVER_BIN)

frontend:
	cd frontend && npm install --no-audit --no-fund && npm run build

build: backend frontend

run: $(SERVER_BIN)
	./$(SERVER_BIN)

clean:
	rm -f $(SERVER_BIN) backend/*.o
	rm -rf frontend/dist
