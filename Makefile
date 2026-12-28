CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -pthread
TARGET  = dosya_izin
SRC     = src/dosya_izin_sistemi.c src/os_demolari.c src/parola.c
HDR     = src/os_demolari.h src/parola.h

all: $(TARGET)

$(TARGET): $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $@ $(SRC)

demo fork thread sinyal zamanla kilitlenme: $(TARGET)
	./$(TARGET) --$@

run: $(TARGET)
	./$(TARGET)

test: $(TARGET)
	sh tests/test.sh ./$(TARGET)

clean:
	rm -f $(TARGET) erisim.log basarisiz_erisimler.log sanal_disk.img sanal_disk.img.bozuk sanal_disk.tmp

.PHONY: all demo fork thread sinyal zamanla kilitlenme run test clean
