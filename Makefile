CC      = gcc
CFLAGS  = -Wall -Wextra -O2
TARGET  = dosya_izin
SRC     = src/dosya_izin_sistemi.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

demo: $(TARGET)
	./$(TARGET) --demo

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET) erisim.log basarisiz_erisimler.log sanal_disk.img sanal_disk.img.bozuk sanal_disk.tmp

.PHONY: all demo run clean
