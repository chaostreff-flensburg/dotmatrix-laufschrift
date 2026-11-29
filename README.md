# dotmatrix-laufschrift
20 8x8 Dot-Matrix Module mit MAX7219 Treibern in einer Reihe

Derzeit geschrieben für ein ESP32-S3 Super Mini Board.

## Arduino Board config
- Board: `ESP32S3 Dev Module`
- USB CDC Enabled on Boot: `Enabled`

## Verbindungen

| Board pin | MAX7219 module pin |
| --- | --- |
| 5V | VCC |
| GND | GND |
| 10 | DIN |
| 9 | CS |
| 8 | CLK |
