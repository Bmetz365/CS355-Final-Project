CC = gcc
CFLAGS = -Wall -Wextra -std=c99
LDFLAGS = -lncurses

TARGET = mario
SRC = Mario.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)