# Derleyici ve bayraklar ayarlanıyor. Uyarılar ve paylaşımlı bellek için gerekli kütüphaneler eklendi.
# Compiler and flags are set. Warnings and required libraries for shared memory are added.
CC = gcc
CFLAGS = -Wall -Wextra -g -O2
LDFLAGS = -pthread -lrt

# Çıktı dosyasının adı ödev dokümanındaki örnek kullanıma göre belirlendi.
# The output file name is determined according to the example usage in the assignment document.
TARGET = hw3

# Tüm kaynak dosyalar sisteme dahil ediliyor.
# All source files are included in the system.
SRCS = main.c carriers.c sorting.c elevators.c
OBJS = $(SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $(TARGET) $(OBJS) $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET) output.txt