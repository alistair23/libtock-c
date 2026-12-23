/*
   RadioLib Non-Arduino Tock Library LoRaWAN test application

   Licensed under the MIT or Apache License

   Copyright (c) 2023 Alistair Francis <alistair@alistair23.me>
 */

// include the library
#include <RadioLib.h>

// include the hardware abstraction layer
#include "libtockHal.h"

// Include some libtock-c helpers
#include <libtock-sync/sensors/humidity.h>
#include <libtock-sync/sensors/lightning.h>
#include <libtock-sync/sensors/moisture.h>
#include <libtock-sync/sensors/rainfall.h>
#include <libtock-sync/sensors/temperature.h>
#include <libtock-sync/services/alarm.h>
#include <libtock-sync/storage/kv.h>

#include "CayenneLPP.h"

/* These need to be updated to use values from your LoRaWAN server */
uint64_t joinEUI   = 0x0000000000000000;
uint64_t devEUI    = 0x0000000000000000;
uint8_t appKey[16] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
uint8_t nwkKey[16] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

// regional choices: EU868, US915, AU915, AS923, IN865, KR920, CN780, CN500
const LoRaWANBand_t* Region = &AU915;
const uint8_t subBand       = 2;

#define MAX_PAYLOAD_SIZE 28

#define JOIN_EUI_KEY_LEN  8
uint8_t join_eui_key_buf[JOIN_EUI_KEY_LEN] = "joinEUI";

#define DEV_EUI_KEY_LEN  7
uint8_t dev_eui_key_buf[DEV_EUI_KEY_LEN] = "devEUI";

#define NWK_KEY_KEY_LEN  7
uint8_t nwk_key_key_buf[NWK_KEY_KEY_LEN] = "nwkKey";

#define APP_KEY_KEY_LEN  7
uint8_t app_key_key_buf[APP_KEY_KEY_LEN] = "appKey";

#define INTERNAL_NONCE_KEY_LEN  10
uint8_t internal_nonce_key_buf[INTERNAL_NONCE_KEY_LEN] = "int-nonce";

#define INTERNAL_SESSION_KEY_LEN  12
uint8_t internal_session_key_buf[INTERNAL_SESSION_KEY_LEN] = "int-session";

#define KV_DATA_LEN 8
uint8_t kv_data_buf[KV_DATA_LEN];

uint8_t internal_nonce_data_buf[RADIOLIB_LORAWAN_NONCES_BUF_SIZE];
uint8_t internal_session_data_buf[RADIOLIB_LORAWAN_SESSION_BUF_SIZE];

static libtock_alarm_t wdt_alarm;

// Lightning strikes detected since the last successful transmission, and the
// current estimated storm distance (in km). The distance is updated by both
// strikes and the sensor's distance estimation, and is
// `LIGHTNING_NO_DISTANCE` when there is no storm in range.
#define LIGHTNING_NO_DISTANCE UINT32_MAX

// The AS3935 statistical memory depth is 15 minutes. If no strikes or distance
// updates have occurred for this long, the storm is considered out of range.
#define STORM_TIMEOUT_MS (15 * 60 * 1000)

static uint32_t lightning_strikes   = 0;
static uint32_t storm_distance_km   = LIGHTNING_NO_DISTANCE;
static uint32_t last_storm_event_ms = 0;

// Convert a delay in ms to an alarm duration, compensating for the board's
// clock drift in the same way as `TockRadioLibHal::delay()`.
static uint32_t drift_compensated_ms(uint32_t ms) {
#if !defined(RADIOLIB_CLOCK_DRIFT_MS)
  return ms;
#else
  return static_cast<uint32_t>(static_cast<uint64_t>(ms) * 1000 / (1000 + RADIOLIB_CLOCK_DRIFT_MS));
#endif
}

// Set to end the wait between transmissions early.
static bool wake_up = false;
static libtock_alarm_t wait_alarm;

// The SX1262 transmit burst false triggers the AS3935, so strikes detected
// while transmitting or for this long afterwards are ignored.
#define LIGHTNING_TX_GUARD_MS 5000
static bool transmitting       = false;
static uint32_t last_tx_end_ms = 0;

static uint32_t now_ms(void) {
  struct timeval tv;
  libtock_alarm_gettimeasticks(&tv);
  return tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

static void set_storm_distance(uint32_t distance) {
  storm_distance_km   = distance == LIBTOCK_LIGHTNING_OUT_OF_RANGE ? LIGHTNING_NO_DISTANCE : distance;
  last_storm_event_ms = now_ms();
}

// Only count strikes detected outside of radio transmissions. This discards
// about [TX time + LIGHTNING_TX_GUARD_MS] ms of detection time per packet.
static void record_strike(uint32_t distance) {
  uint32_t now = now_ms();
  if (transmitting || now - last_tx_end_ms < LIGHTNING_TX_GUARD_MS) {
    return;
  }

  lightning_strikes++;
  set_storm_distance(distance);

  // Transmit the strike as soon as possible
  wake_up = true;
}

static void wait_alarm_cb(__attribute__ ((unused)) uint32_t now,
                          __attribute__ ((unused)) uint32_t scheduled,
                          __attribute__ ((unused)) void*    opaque) {
  wake_up = true;
}

static void lightning_cb(returncode_t ret, uint32_t distance) {
  if (ret != RETURNCODE_SUCCESS) {
    // A sensor error while enabling the sensor should not cause a packet, so
    // report it but don't count it as a strike.
    return;
  }

  record_strike(distance);
}

static void lightning_distance_cb(uint32_t distance) {
  set_storm_distance(distance);

  // Report the new distance as soon as possible
  wake_up = true;
}

// Retrieve the joinEUI from the Tock K/V store
static int retrieve_join_eui(void) {
  uint32_t value_len;
  returncode_t ret;

  if (!libtocksync_kv_exists()) {
    return 1;
  }

  ret = libtocksync_kv_get(join_eui_key_buf, JOIN_EUI_KEY_LEN, kv_data_buf, KV_DATA_LEN, &value_len);

  if (ret == RETURNCODE_SUCCESS) {
    // We found the key, set the global variable
    joinEUI = (uint64_t) kv_data_buf[0] |
              ((uint64_t) kv_data_buf[1] << 8) |
              ((uint64_t) kv_data_buf[2] << 16) |
              ((uint64_t) kv_data_buf[3] << 24) |
              ((uint64_t) kv_data_buf[4] << 32) |
              ((uint64_t) kv_data_buf[5] << 40) |
              ((uint64_t) kv_data_buf[6] << 48) |
              ((uint64_t) kv_data_buf[7] << 56);
    return 0;
  } else {
    return 1;
  }
}

// Retrieve the devEUI from the Tock K/V store
static int retrieve_dev_eui(void) {
  uint32_t value_len;
  returncode_t ret;

  if (!libtocksync_kv_exists()) {
    return 1;
  }

  ret = libtocksync_kv_get(dev_eui_key_buf, DEV_EUI_KEY_LEN, kv_data_buf, KV_DATA_LEN, &value_len);

  if (ret == RETURNCODE_SUCCESS) {
    // We found the key, set the global variable
    devEUI = (uint64_t) kv_data_buf[0] |
             ((uint64_t) kv_data_buf[1] << 8) |
             ((uint64_t) kv_data_buf[2] << 16) |
             ((uint64_t) kv_data_buf[3] << 24) |
             ((uint64_t) kv_data_buf[4] << 32) |
             ((uint64_t) kv_data_buf[5] << 40) |
             ((uint64_t) kv_data_buf[6] << 48) |
             ((uint64_t) kv_data_buf[7] << 56);
    return 0;
  } else {
    return 1;
  }
}

// Retrieve the nwkKey from the Tock K/V store
static int retrieve_nwk_key(void) {
  uint32_t value_len;
  returncode_t ret;

  if (!libtocksync_kv_exists()) {
    return 1;
  }

  ret = libtocksync_kv_get(nwk_key_key_buf, NWK_KEY_KEY_LEN, nwkKey, 16, &value_len);

  if (ret == RETURNCODE_SUCCESS) {
    return 0;
  } else {
    return 1;
  }
}

// Retrieve the appKey from the Tock K/V store
static int retrieve_app_key(void) {
  uint32_t value_len;
  returncode_t ret;

  if (!libtocksync_kv_exists()) {
    return 1;
  }

  ret = libtocksync_kv_get(app_key_key_buf, APP_KEY_KEY_LEN, appKey, 16, &value_len);

  if (ret == RETURNCODE_SUCCESS) {
    return 0;
  } else {
    return 1;
  }
}

static int retrieve_internal_nonces(void) {
  uint32_t value_len;
  returncode_t ret;

  if (!libtocksync_kv_exists()) {
    return 1;
  }

  ret = libtocksync_kv_get(internal_nonce_key_buf, INTERNAL_NONCE_KEY_LEN, internal_nonce_data_buf,
                           RADIOLIB_LORAWAN_NONCES_BUF_SIZE, &value_len);

  if (ret == RETURNCODE_SUCCESS) {
    return 0;
  } else {
    return 1;
  }
}

static int set_internal_nonces(const uint8_t* persistentBuffer) {
  returncode_t ret;

  if (!libtocksync_kv_exists()) {
    return 1;
  }

  ret = libtocksync_kv_set(internal_nonce_key_buf, INTERNAL_NONCE_KEY_LEN, persistentBuffer,
                           RADIOLIB_LORAWAN_NONCES_BUF_SIZE);

  if (ret == RETURNCODE_SUCCESS) {
    printf("Set internal nonce buffer\r\n");
    return 0;
  } else {
    return 1;
  }
}

static int retrieve_internal_session(void) {
  uint32_t value_len;
  returncode_t ret;

  if (!libtocksync_kv_exists()) {
    return 1;
  }

  ret = libtocksync_kv_get(internal_session_key_buf, INTERNAL_SESSION_KEY_LEN, internal_session_data_buf,
                           RADIOLIB_LORAWAN_SESSION_BUF_SIZE, &value_len);

  if (ret == RETURNCODE_SUCCESS) {
    return 0;
  } else {
    return 1;
  }
}

static int set_internal_session(const uint8_t* persistentBuffer) {
  returncode_t ret;

  if (!libtocksync_kv_exists()) {
    return 1;
  }

  ret = libtocksync_kv_set(internal_session_key_buf, INTERNAL_SESSION_KEY_LEN, persistentBuffer,
                           RADIOLIB_LORAWAN_SESSION_BUF_SIZE);

  if (ret == RETURNCODE_SUCCESS) {
    printf("Set internal session buffer\r\n");
    return 0;
  } else {
    printf("Fail internal session buffer\r\n");
    return 1;
  }
}

// Retrieve the LoRaWAN keys from the Tock K/V store
static int retrieve_keys(void) {
  if (retrieve_join_eui() == 0) {
    printf("Retrieve joinEUI key from storage: 0x%lx%lx\r\n",
           (uint32_t)(joinEUI >> 32), (uint32_t)joinEUI);
  } else {
    printf("Unable to retrieve joinEUI key from storage\r\n");
    return 1;
  }

  if (retrieve_dev_eui() == 0) {
    printf("Retrieve devEUI key from storage: 0x%lx%lx\r\n",
           (uint32_t)(devEUI >> 32), (uint32_t)devEUI);
  } else {
    printf("Unable to retrieve devEUI key from storage\r\n");
    return 1;
  }

  if (retrieve_nwk_key() == 0) {
    printf("Retrieve nwkKey key from storage\r\n");
  } else {
    printf("Unable to retrieve nwkKey key from storage\r\n");
    return 1;
  }

  if (retrieve_app_key() == 0) {
    printf("Retrieve appKey key from storage\r\n");
  } else {
    printf("Unable to retrieve appKey key from storage\r\n");
    return 1;
  }

  return 0;
}

static int garbage_collect(void) {
  int ret = libtocksync_kv_garbage_collect();

  if (ret == RETURNCODE_SUCCESS) {
    return 0;
  } else {
    printf("Garbage Collection Failed\r\n");
    return 1;
  }
}

static void wdt_alarm_cb(__attribute__ ((unused)) uint32_t now,
                         __attribute__ ((unused)) uint32_t scheduled,
                         __attribute__ ((unused)) void*    opaque) {

  tock_restart(1);
}

static bool within_percent(int current, int past) {
  int lowest  = (past * 80) / 100;
  int highest = (past * 120) / 100;

  if (past == 0 && current != 0) {
    return true;
  }

  if (lowest <= current && current <= highest) {
    return false;
  }

  return true;
}

// the entry point for the program
int main(void) {
  CayenneLPP Payload(MAX_PAYLOAD_SIZE);

  // Record the boot time so strikes in the first few seconds of running are
  // not incorrectly assumed to be caused by a transmission.
  last_tx_end_ms = now_ms();

  // Setup alarm to reset app in 1 minute
  libtock_alarm_in_ms(1 * 60 * 1000, wdt_alarm_cb, NULL, &wdt_alarm);

  // Retrieve the LoRaWAN keys from the Tock K/V store
  if (retrieve_keys()) {
    tock_restart(1);
  }

  if (garbage_collect()) {
    tock_restart(1);
  }

  printf("[SX1261] Initialising Radio ... \r\n");

  // create a new instance of the HAL class
  TockRadioLibHal* hal = new TockRadioLibHal();
  int state;

  // now we can create the radio module
  // pinout corresponds to the SparkFun LoRa Thing Plus - expLoRaBLE
  // NSS pin:   0
  // DIO1 pin:  2
  // NRST pin:  4
  // BUSY pin:  1
  SX1262 tock_module = new Module(hal, RADIOLIB_RADIO_NSS, RADIOLIB_RADIO_DIO_1, RADIOLIB_RADIO_RESET,
                                  RADIOLIB_RADIO_BUSY);
  LoRaWANNode node(&tock_module, Region, subBand);

  // Setup the radio
  // The settings here work for the SparkFun LoRa Thing Plus - expLoRaBLE
  node.scanGuard   = 30;
  tock_module.XTAL = true;
  state = tock_module.begin(915.0);

  if (state != RADIOLIB_ERR_NONE) {
    printf("begin failed, code %d\r\n", state);
    tock_restart(1);
  }

  node.beginOTAA(joinEUI, devEUI, nwkKey, appKey);

  if (retrieve_internal_nonces() == 0) {
    printf("Found existing nonce\n");
    node.setBufferNonces(internal_nonce_data_buf);
  }

  if (retrieve_internal_session() == 0) {
    printf("Using existing session data\n");

    state = node.setBufferSession(internal_session_data_buf);

    if (state != 0) {
      printf("setBufferSession failed, code %d\r\n", state);
    }
  }

  state = node.activateOTAA();

  // The DevNonce is incremented on every JoinRequest sent, even if the
  // join fails. Persist it every time, otherwise the next attempt (or
  // boot) reuses a DevNonce the network server has already seen and the
  // JoinRequest is silently rejected as a replay.
  set_internal_nonces(node.getBufferNonces());

  if (state == RADIOLIB_LORAWAN_SESSION_RESTORED) {
    printf("activateOTAA restored session\r\n");
  } else if (state != RADIOLIB_LORAWAN_NEW_SESSION) {
    printf("activateOTAA failed, code %d\r\n", state);
    tock_restart(1);
  }

  printf("activate success!\r\n");

  set_internal_session(node.getBufferSession());

  hal->detachInterrupt(RADIOLIB_RADIO_DIO_1);
  hal->pinMode(RADIOLIB_RADIO_DIO_1, TOCK_RADIOLIB_PIN_INPUT);

  bool temp_exists = false;
  bool humi_exists = false;
  bool mois_exists = false;
  bool rain_exists = false;
  bool ligtning_exists = false;
  int temp = 0, past_temp = -1;
  int humi = 0, past_humi = -1;
  int mois = 0, past_mois = -1;
  uint32_t rain = 0, past_rain = -1;
  uint32_t past_lightning_strikes = -1;
  uint32_t past_storm_distance_km = LIGHTNING_NO_DISTANCE;
  int loop_skip_count = 0;

  printf("Probing sensors.\r\n");

  if (libtocksync_temperature_exists()) {
    printf("Temperature sensor exists.\r\n");
    temp_exists = true;
  }

  if (libtocksync_humidity_exists()) {
    printf("Humidity sensor exists.\r\n");
    humi_exists = true;
  }

  if (libtock_moisture_exists()) {
    printf("Moisture sensor exists.\r\n");
    mois_exists = true;
  }

  if (libtocksync_rainfall_exists()) {
    printf("Rainfall sensor exists.\r\n");
    rain_exists = true;
  }

  if (libtock_lightning_exists()) {
    printf("Lightning sensor exists.\r\n");
    // Strikes are counted in the background by `lightning_cb()`, including
    // while waiting between transmissions.
    if (libtock_lightning_set_distance_callback(lightning_distance_cb) != RETURNCODE_SUCCESS ||
        libtock_lightning_start(lightning_cb) != RETURNCODE_SUCCESS) {
      printf("Unable to start the lightning sensor\r\n");
    } else {
      ligtning_exists = true;
    }
  }

  libtock_alarm_ms_cancel(&wdt_alarm);

  // loop forever
  for ( ;;) {
    // Setup alarm to reset app in 15 minutes
    libtock_alarm_in_ms(15 * 60 * 1000, wdt_alarm_cb, NULL, &wdt_alarm);

    // If no lightning strikes or distance updates have occurred for
    // STORM_TIMEOUT_MS, the storm has passed out of range.
    if (storm_distance_km != LIGHTNING_NO_DISTANCE &&
        (now_ms() - last_storm_event_ms >= STORM_TIMEOUT_MS)) {
      storm_distance_km = LIGHTNING_NO_DISTANCE;
    }

    Payload.reset();

    // Read some sensor data from the board
    if (temp_exists) {
      if (libtocksync_temperature_read(&temp) == RETURNCODE_SUCCESS) {
        Payload.addTemperature(0, (float) temp / 100);
      }
    }
    if (humi_exists) {
      if (libtocksync_humidity_read(&humi) == RETURNCODE_SUCCESS) {
        Payload.addRelativeHumidity(0, (float) humi / 100);
      }
    }
    if (mois_exists) {
      if (libtocksync_moisture_read(&mois) == RETURNCODE_SUCCESS) {
        Payload.addRelativeHumidity(1, (float) mois / 100);
      }
    }
    if (rain_exists) {
      if (libtocksync_rainfall_read(&rain, 1) == RETURNCODE_SUCCESS) {
        Payload.addAnalogInput(0, (float) rain / 1000);
      }
      if (libtocksync_rainfall_read(&rain, 24) == RETURNCODE_SUCCESS) {
        Payload.addAnalogInput(1, (float) rain / 1000);
      }
    }
    if (ligtning_exists) {
      Payload.addAnalogInput(2, lightning_strikes);
      if (storm_distance_km != LIGHTNING_NO_DISTANCE) {
        Payload.addAnalogInput(3, storm_distance_km);
      } else {
        Payload.addAnalogInput(3, 0);
      }
    }

    if ((within_percent(temp, past_temp) ||
         within_percent(humi, past_humi) ||
         within_percent(mois, past_mois) ||
         within_percent(rain, past_rain) ||
         within_percent(lightning_strikes, past_lightning_strikes) ||
         storm_distance_km != past_storm_distance_km ||
         loop_skip_count >= 11) &&
        Payload.getSize() > 0) {

      past_temp = temp;
      past_humi = humi;
      past_mois = mois;
      past_rain = rain;
      past_lightning_strikes = lightning_strikes;
      past_storm_distance_km = storm_distance_km;

      // Avoid transmit delays if the timer wraps around by clearing the
      // next transmit schedule
      node.scheduleTransmission(0);

      transmitting   = true;
      state          = node.sendReceive(Payload.getBuffer(), Payload.getSize());
      transmitting   = false;
      last_tx_end_ms = now_ms();

      if (state >= 0) {
        // the packet was successfully transmitted, so the reported strikes
        // are accounted for. Strikes that arrived during the transmission
        // (outside of the TX guard period) trigger the next packet.
        lightning_strikes = 0;
      } else {
        printf("failed to transmit, code %d\r\n", state);
      }

      set_internal_nonces(node.getBufferNonces());
      set_internal_session(node.getBufferSession());
      if (garbage_collect()) {
        tock_restart(1);
      }

      loop_skip_count = 0;
    } else {
      loop_skip_count++;
    }

    libtock_alarm_ms_cancel(&wdt_alarm);

    // Never transmit more than once a minute.
    hal->delay(60 * 1000);

    // Then wait for the rest of the 10 minutes, or until lightning is detected
    // or the storm distance changes.
    wake_up = false;
    if (lightning_strikes == 0 && storm_distance_km == past_storm_distance_km) {
      libtock_alarm_in_ms(drift_compensated_ms(9 * 60 * 1000), wait_alarm_cb, NULL, &wait_alarm);
      yield_for(&wake_up);
      libtock_alarm_ms_cancel(&wait_alarm);
    }
  }

  return 0;
}
