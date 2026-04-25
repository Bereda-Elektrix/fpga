import socket
import json
import time
import math
import matplotlib.pyplot as plt
import matplotlib.ticker as mticker
from collections import deque

SERVER_IP = "192.168.100.158"
SERVER_PORT = 5000

window = 1000
times = deque(maxlen=window)
ax_g, ay_g, az_g = deque(maxlen=window), deque(maxlen=window), deque(maxlen=window)
temp, hum, press = deque(maxlen=window), deque(maxlen=window), deque(maxlen=window)
dist_cm = deque(maxlen=window)

plt.ion()
fig, axs = plt.subplots(5, 1, figsize=(12, 11), sharex=True)
fig.suptitle("Dane z czujników (ostatnie próbki)")

# 1) Accel
line_ax, = axs[0].plot([], [], label="AX")
line_ay, = axs[0].plot([], [], label="AY")
line_az, = axs[0].plot([], [], label="AZ")
axs[0].legend(loc="upper left"); axs[0].set_ylabel("Accel [g]"); axs[0].grid(True)

# 2) Temp
line_temp, = axs[1].plot([], [], label="Temp")
axs[1].set_ylabel("Temp [°C]"); axs[1].grid(True)

# 3) Hum
line_hum, = axs[2].plot([], [], label="Hum")
axs[2].set_ylabel("Hum [%]"); axs[2].grid(True)

# 4) Press
line_press, = axs[3].plot([], [], label="Press")
axs[3].set_ylabel("Press [hPa]"); axs[3].grid(True)
axs[3].yaxis.set_major_formatter(mticker.FormatStrFormatter("%.1f"))

# 5) Distance
line_dist, = axs[4].plot([], [], label="Distance")
axs[4].set_ylabel("Dist [cm]"); axs[4].set_xlabel("Czas"); axs[4].grid(True)

def get_float(d, key):
    """Bezpiecznie pobierz float z JSON; akceptuje liczby i stringi, 'null' -> NaN."""
    v = d.get(key, None)
    if v is None or v == "null":
        return math.nan
    try:
        return float(v)
    except (ValueError, TypeError):
        return math.nan

try:
    with socket.create_connection((SERVER_IP, SERVER_PORT)) as s, s.makefile("r") as sf:
        while True:
            s.sendall(b"GET\n")
            line = sf.readline()
            if not line:
                print("Rozłączono przez serwer.")
                break

            try:
                resp = json.loads(line)
            except json.JSONDecodeError:
                print("Niepoprawny JSON:", line.strip())
                continue

            # Klucze serwera: ax_g, ay_g, az_g, temp_c, press_hpa, hum, dist_cm/dist_mm
            axv = get_float(resp, "ax_g")
            ayv = get_float(resp, "ay_g")
            azv = get_float(resp, "az_g")
            Tv  = get_float(resp, "temp_c")
            Pv  = get_float(resp, "press_hpa")
            Hv  = get_float(resp, "hum")

            Dcm = get_float(resp, "dist_cm")
            if math.isnan(Dcm):
                Dmm = get_float(resp, "dist_mm")
                if not math.isnan(Dmm):
                    Dcm = Dmm / 10.0

            # dodaj próbkę
            t = time.strftime("%H:%M:%S")
            times.append(t)
            ax_g.append(axv); ay_g.append(ayv); az_g.append(azv)
            temp.append(Tv); hum.append(Hv); press.append(Pv)
            dist_cm.append(Dcm)

            x = range(len(times))

            line_ax.set_data(x, ax_g); line_ay.set_data(x, ay_g); line_az.set_data(x, az_g)
            axs[0].relim(); axs[0].autoscale_view()

            line_temp.set_data(x, temp)
            axs[1].relim(); axs[1].autoscale_view()

            line_hum.set_data(x, hum)
            axs[2].relim(); axs[2].autoscale_view()

            line_press.set_data(x, press)
            axs[3].relim(); axs[3].autoscale_view()

            line_dist.set_data(x, dist_cm)  # NaN powoduje „dziury” na wykresie
            axs[4].relim(); axs[4].autoscale_view()

            plt.pause(0.01)

except Exception as e:
    print("Błąd połączenia:", e)

