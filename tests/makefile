CC ?= gcc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Werror
INCLUDES = -I../app

TARGET = test_measure

all: $(TARGET)

$(TARGET): test_measure.c ../app/measure.c ../app/measure.h
	$(CC) $(CFLAGS) $(INCLUDES) test_measure.c ../app/measure.c -o $(TARGET)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)
