# Zynq UltraScale+ (AXU2CGA): sterowniki Linux i czujniki na AXI

Projekt na płytkę **ALINX AXU2CGA** (Zynq UltraScale+ MPSoC). Peryferia AXI w logice programowalnej są obsługiwane z Linuksa zbudowanego w Buildroot: przez własne moduły jądra, programy w C i serwis TCP, który wysyła pomiary do wykresów na komputerze.

```
czujniki ── I2C / SPI ── AXI IIC / AXI Quad SPI (PL)
                               │
                      moduły jądra (/dev/axi_iicdrv, /dev/axi_spidrv)
                               │ ioctl
                      socket_service (C) ── TCP/JSON :5000 ── socket_app.py (wykresy)
```

## Co jest w środku

| Katalog | Zawartość |
|---|---|
| `linux/iic_drv`, `linux/spi_drv` | sterowniki znakowe AXI IIC i AXI Quad SPI: MMIO, `ioctl`, mutex |
| `linux/gpio` | obsługa AXI GPIO z przestrzeni użytkownika, przerwania przez UIO, szkielet platform drivera |
| `linux/fir` | ćwiczebny sterownik znakowy z buforem odczytu i zapisu |
| `linux/sensors_inits`, `linux/vl53lox` | uruchomienie BME280, HMC5883L, MPU6050 i VL53L0X |
| `linux/app_socket` | serwis TCP zbierający dane z MPU6050, BME280 i VL53L0X |
| `tools/socket_app.py` | klient w Pythonie rysujący pomiary na żywo |
| `buildroot`, `device-tree` | konfiguracja systemu i jądra oraz opis sprzętu |
| `docs/Raport.pdf` | pełny opis, mapa adresów i schemat blokowy z Vivado (także tor FFT z DMA) |

Repozytorium nie zawiera projektu Vivado; część PL jest opisana w raporcie.

## Budowanie

Potrzebny jest toolchain i drzewo jądra z Buildroot 2023.02.9. Domyślne ścieżki w plikach `Makefile` są lokalne, więc podaj własne:

```bash
BR=/sciezka/do/buildroot/output
make -C linux/iic_drv KDIR=$BR/build/linux-custom CROSS_COMPILE=$BR/host/bin/aarch64-linux-
make -C linux/app_socket BR_OUT=$BR
```

Na płytce, po skopiowaniu plików:

```bash
insmod iic_drv.ko
insmod spi_drv.ko
./socket_service
```

Na komputerze ustaw `SERVER_IP` w `tools/socket_app.py` i uruchom go (wymaga `matplotlib`).

## O projekcie

Dwuosobowy projekt studencki, Politechnika Warszawska.
