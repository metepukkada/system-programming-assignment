CC     = gcc
CFLAGS = -Wall -Wextra -std=c99 -g

TARGET = tarsau
SRC    = tarsau.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET)

.PHONY: all clean