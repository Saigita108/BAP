#!/bin/bash
# Boektopia - automatisch opstarten
# Eenmalig uitvoeren op de Raspberry Pi, met de ESP32 via USB aangesloten:
#   bash install-autostart.sh
# Daarna herstarten. Vanaf dan start alles vanzelf op.

set -e
USER_NAME="$(whoami)"
APP_DIR="/home/$USER_NAME/boektopia"
URL="http://localhost:8000"

if [ ! -f "$APP_DIR/index.html" ]; then
  echo "FOUT: $APP_DIR/index.html niet gevonden."
  echo "Kopieer eerst de map 'display' naar $APP_DIR (zie handleiding)."
  exit 1
fi

echo "== 1/5 Programma's installeren"
sudo apt update
sudo apt install -y python3 curl
command -v chromium >/dev/null || command -v chromium-browser >/dev/null || sudo apt install -y chromium
BROWSER="$(command -v chromium || command -v chromium-browser)"

echo "== 2/5 Lokale server als achtergronddienst (vervangt 'python3 -m http.server')"
sudo tee /etc/systemd/system/boektopia-server.service >/dev/null <<EOF
[Unit]
Description=Boektopia lokale webserver
After=network.target

[Service]
User=$USER_NAME
WorkingDirectory=$APP_DIR
ExecStart=/usr/bin/python3 -m http.server 8000 --bind 127.0.0.1
Restart=always

[Install]
WantedBy=multi-user.target
EOF
sudo systemctl daemon-reload
sudo systemctl enable --now boektopia-server.service

echo "== 3/5 Chromium toestemming geven voor de ESP32 (geen 'Connect board' meer nodig)"
sudo usermod -aG dialout "$USER_NAME"
PORT="$(ls /dev/ttyACM* /dev/ttyUSB* 2>/dev/null | head -n1 || true)"
VID=""
if [ -n "$PORT" ]; then
  VID="$(udevadm info -q property -n "$PORT" | sed -n 's/^ID_VENDOR_ID=//p')"
fi
for DIR in /etc/chromium/policies/managed /etc/chromium-browser/policies/managed; do
  sudo mkdir -p "$DIR"
  if [ -n "$VID" ]; then
    echo "   ESP32 gevonden op $PORT (USB vendor $VID)"
    echo "{\"SerialAllowUsbDevicesForUrls\":[{\"devices\":[{\"vendor_id\":$((16#$VID))}],\"urls\":[\"$URL\"]}]}" \
      | sudo tee "$DIR/boektopia.json" >/dev/null
  else
    echo "   LET OP: geen ESP32 gevonden, alle seriële poorten worden toegelaten."
    echo "{\"SerialAllowAllPortsForUrls\":[\"$URL\"]}" | sudo tee "$DIR/boektopia.json" >/dev/null
  fi
done

echo "== 4/5 Startscript voor het scherm (kiosk-modus, volledig scherm)"
cat > "/home/$USER_NAME/start-boektopia.sh" <<EOF
#!/bin/bash
# Wacht tot de server klaar is
until curl -s $URL >/dev/null; do sleep 1; done
# Geen 'Pagina's herstellen?'-melding na stroomonderbreking
PREF="\$HOME/.config/chromium/Default/Preferences"
[ -f "\$PREF" ] && sed -i 's/"exited_cleanly":false/"exited_cleanly":true/; s/"exit_type":"[A-Za-z]*"/"exit_type":"Normal"/' "\$PREF"
# Chromium opnieuw starten als het ooit sluit of crasht
while true; do
  $BROWSER --kiosk --noerrdialogs --disable-infobars --no-first-run \\
    --password-store=basic --autoplay-policy=no-user-gesture-required \\
    --check-for-update-interval=31536000 $URL
  sleep 2
done
EOF
chmod +x "/home/$USER_NAME/start-boektopia.sh"

mkdir -p "/home/$USER_NAME/.config/labwc"
AUTOSTART="/home/$USER_NAME/.config/labwc/autostart"
touch "$AUTOSTART"
grep -q start-boektopia "$AUTOSTART" || echo "/home/$USER_NAME/start-boektopia.sh &" >> "$AUTOSTART"

echo "== 5/5 Raspberry Pi instellingen"
set +e
sudo raspi-config nonint do_wayland W3        # bureaublad-systeem labwc
# automatisch inloggen op bureaublad (nieuwe en oude versies van raspi-config)
if grep -q "^do_boot_target" /usr/bin/raspi-config; then
  sudo raspi-config nonint do_boot_target B2
  sudo raspi-config nonint do_autologin 2
else
  sudo raspi-config nonint do_boot_behaviour B4
fi
sudo raspi-config nonint do_blanking 1        # scherm nooit zwart laten worden

echo ""
echo "KLAAR. Herstart nu met:  sudo reboot"
