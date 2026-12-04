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

## Mastodon-Anbindung
Ein Hintergrund-Task ([mastodon.cpp](src/mastodon.cpp)) fragt alle `pollIntervalMillis` die Erwähnungen des Accounts ab, zu dem der Token gehört. Der neueste öffentliche (oder nicht gelistete) Beitrag, der alle `requiredTags` enthält, setzt den Account des Autors (z. B. `@user@chaos.social`) in `messageTemplate` an der Stelle `%u` ein. Der letzte Account bleibt über einen Neustart hinweg erhalten.

- Einstellungen: [config.h](include/config.h) (Instanz, Hashtags, Text, gesperrte Accounts, Pins)
- WLAN und Token: `secrets.h` (aus [secrets.h.example](include/secrets.h.example))
- Root-Zertifikat der Instanz: `certificate.h` (aus [certificate.h.example](include/certificate.h.example))
- NTP-Server: [network_time.h](include/network_time.h)
