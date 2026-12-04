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

## Mastodon Token generieren
1. Melde dich mit deinem Mastodon Account an.
2. Gehe zu Einstellungen -> Entwicklung -> Neue Anwendung.
3. Gebe einen passenden Namen an und wähle unter Befugnisse nur `read:notifications` aus.
4. Klicke nun auf die erstelle App und kopiere den Token unter "Dein Zugriffstoken".
5. Öffne jetzt die [secrets.h.example](include/secrets.h.example) und ersetze den Wert `MASTODON_TOKEN` mit diesem Token.
6. Nenne diese Abschließend in `secrets.h` um.
