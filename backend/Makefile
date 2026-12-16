CC = gcc
CFLAGS = -O2 -Wall -Wextra -std=gnu99 -D_WIN32_WINNT=0x0601 -D__USE_MINGW_ANSI_STDIO=1 -Iinclude -Ithird_party/sqlite
LDFLAGS = -lws2_32 -lm

CORE_SRCS = src/common.c src/json.c src/database.c src/auth.c src/priority.c \
            src/location.c src/sos.c src/responder.c src/assignment.c \
            src/status.c src/notification.c src/reports.c src/messages.c src/contacts.c
CORE_OBJS = $(patsubst src/%.c,build/%.o,$(CORE_SRCS))

SQLITE_OBJ = build/sqlite3.o
SERVER_OBJS = $(CORE_OBJS) build/server.o build/main.o $(SQLITE_OBJ)
TEST_OBJS = $(CORE_OBJS) build/test_algorithms.o $(SQLITE_OBJ)

all: build/sos_server.exe build/test_algorithms.exe

build:
	mkdir build

$(SQLITE_OBJ): third_party/sqlite/sqlite_mingw.c third_party/sqlite/sqlite3.c
	$(CC) -O2 -D_WIN32_WINNT=0x0601 -c third_party/sqlite/sqlite_mingw.c -o $(SQLITE_OBJ)

build/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

build/test_algorithms.o: tests/test_algorithms.c
	$(CC) $(CFLAGS) -c $< -o $@

build/sos_server.exe: $(SERVER_OBJS)
	$(CC) $(SERVER_OBJS) -o $@ $(LDFLAGS)

build/test_algorithms.exe: $(TEST_OBJS)
	$(CC) $(TEST_OBJS) -o $@ $(LDFLAGS)

test: build/test_algorithms.exe
	./build/test_algorithms.exe

clean:
	rm -f build/*.o build/*.exe
