#pragma once
// Private values of the personal build. Copy this file to secrets.h (not in git) and fill it in.
#define SOLARMAN_IP      "192.168.1.50"   // Solarman Wi-Fi stick of the Deye inverter
#define SOLARMAN_SERIAL  1234567890UL     // logger serial (label on the stick)
#define WEATHER_LAT      0.0              // weather card: place and its title
#define WEATHER_LON      0.0
#define WEATHER_NAME     "Weather"
#define ALERT_REGION_ID  "0"              // air alert band: siren.pp.ua region id
#define DTEK_HOST        "example.com"    // power schedule: server and address code of the dtek app
#define DTEK_CODE        ""               // contains the street address: never publish it
