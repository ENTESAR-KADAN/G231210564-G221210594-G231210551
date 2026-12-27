# Derleyici ve secenekler
CC      = gcc
CFLAGS  = -Wall -Wextra -std=c11 -pthread -Icommon

# Cikti programinin adi
TARGET  = app

# Proje kaynak dosyalari
SRCS    = src/main.c src/producer.c src/consumer.c src/deadlock.c common/utils.c
OBJS    = $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

# Programi derle
$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)

%.o: %.c common/utils.h
	$(CC) $(CFLAGS) -c $< -o $@

# Derlenen dosyalari ve loglari temizle
clean:
	rm -f $(OBJS) $(TARGET)
	rm -rf logs
