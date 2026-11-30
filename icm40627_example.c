/***************************************************************************/ /**
 * @file icm40627_example.c
 * @brief All on-board sensors in one program:
 *        ICM40627 (IMU, SPI) + Si70xx (temp/humidity, I2C) + VEML6035 (light, I2C)
 *        + ICS-43434 stereo microphones (I2S)
 *
 * Prints one JSON line every 2 s, e.g.
 * {"t":32,"h":34,"lux":240,"snd":45.20,"ax":0.01,"ay":-0.02,"az":0.99,"gx":0.12,"gy":-0.30,"gz":0.05}
 *   snd = sound level in dB (louder of the two microphones)
 ******************************************************************************/
#include "rsi_debug.h"
#include "sl_si91x_icm40627.h"
#include "sl_si91x_si70xx.h"
#include "sl_si91x_veml6035.h"
#include "sl_si91x_mic.h"
#include "icm40627_example.h"
#include "sl_sleeptimer.h"
#include "sl_si91x_ssi.h"
#include "rsi_rom_clks.h"
#include "sl_status.h"
#include "sl_si91x_driver_gpio.h"

#define DELAY_PERIODIC_MS1 2000
#define I2C                SI70XX_I2C_INSTANCE
#define TX_THRESHOLD       0
#define RX_THRESHOLD       0
#define USER_REG_1         0xBA

// Microphone settings (same as the working Silicon Labs mic example)
#define MIC_N_CHANNELS         2
#define MIC_SAMPLE_BUFFER_SIZE 512
#define MIC_SAMPLE_RATE        44100
#define MIC_WAIT_LIMIT         5000000UL // safety limit so a mic fault cannot freeze the loop

typedef sl_i2c_config_t sl_i2c_configuration_t;
sl_sleeptimer_timer_handle_t timer1;
boolean_t delay_timeout;
static sl_ssi_handle_t ssi_driver_handle = NULL;
static uint32_t ssi_slave_number         = SSI_SLAVE_0;

static bool imu_ok  = false;
static bool i2c_ok  = false;
static bool veml_ok = false;
static bool mic_ok  = false;

static int16_t mic_buffer[MIC_SAMPLE_BUFFER_SIZE * MIC_N_CHANNELS];

static void on_timeout_timer1(sl_sleeptimer_timer_handle_t *handle, void *data);
static void i2c_leader_callback(sl_i2c_instance_t i2c_instance, uint32_t status);
static sl_status_t enable_icm40627(bool connect);
static void delay_ms(uint32_t ms);
static void imu_setup(void);
static void i2c_sensors_setup(void);
static void mic_setup(void);
static bool mic_read_level(float *level);

void icm40627_example_init(void)
{
  sl_status_t sl_status;

  DEBUGOUT("BOOT: firmware started\n");

  sl_status = enable_icm40627(true);
  if (sl_status != SL_STATUS_OK) {
    DEBUGOUT("BOOT: sensor power enable failed, Error Code: 0x%lx\n", (unsigned long)sl_status);
    return;
  }
  DEBUGOUT("BOOT: sensor power on\n");
  delay_ms(80);

  sl_sleeptimer_start_periodic_timer_ms(&timer1,
                                        DELAY_PERIODIC_MS1,
                                        on_timeout_timer1,
                                        NULL,
                                        0,
                                        SL_SLEEPTIMER_NO_HIGH_PRECISION_HF_CLOCKS_REQUIRED_FLAG);

  imu_setup();
  i2c_sensors_setup();
  mic_setup();

  DEBUGOUT("BOOT: all done, starting readings\n");
}

static void imu_setup(void)
{
  sl_status_t sl_status;
  uint8_t dev_id = 0;

  sl_status = sl_si91x_icm40627_ssi_interface_init(&ssi_driver_handle, ssi_slave_number);
  if (sl_status != SL_STATUS_OK) {
    DEBUGOUT("BOOT: IMU SSI init failed, Error Code: 0x%lx\n", (unsigned long)sl_status);
    return;
  }
  sl_status = sl_si91x_icm40627_software_reset(ssi_driver_handle);
  if (sl_status != SL_STATUS_OK) {
    DEBUGOUT("BOOT: IMU reset failed, Error Code: 0x%lx\n", (unsigned long)sl_status);
    return;
  }
  sl_status = sl_si91x_icm40627_get_device_id(ssi_driver_handle, &dev_id);
  if ((sl_status != SL_STATUS_OK) || (dev_id != ICM40627_DEVICE_ID)) {
    DEBUGOUT("BOOT: IMU device ID check failed (id 0x%x)\n", dev_id);
    return;
  }
  sl_status = sl_si91x_icm40627_init(ssi_driver_handle);
  if (sl_status != SL_STATUS_OK) {
    DEBUGOUT("BOOT: IMU init failed, Error Code: 0x%lx\n", (unsigned long)sl_status);
    return;
  }
  imu_ok = true;
  DEBUGOUT("BOOT: IMU ready\n");
}

static void i2c_sensors_setup(void)
{
  sl_status_t status;
  sl_i2c_configuration_t i2c_config;

  i2c_config.mode           = SL_I2C_LEADER_MODE;
  i2c_config.transfer_type  = SL_I2C_USING_NON_DMA;
  i2c_config.operating_mode = SL_I2C_STANDARD_MODE;
  i2c_config.i2c_callback   = i2c_leader_callback;

  status = sl_i2c_driver_init(I2C, &i2c_config);
  if (status != SL_STATUS_OK) {
    DEBUGOUT("BOOT: I2C init failed, Error Code: 0x%lx\n", (unsigned long)status);
    return;
  }
  status = sl_i2c_driver_configure_fifo_threshold(I2C, TX_THRESHOLD, RX_THRESHOLD);
  if (status != SL_STATUS_OK) {
    DEBUGOUT("BOOT: I2C FIFO setup failed, Error Code: 0x%lx\n", (unsigned long)status);
    return;
  }
  i2c_ok = true;

  if (sl_si91x_si70xx_reset(I2C, SI70XX_SLAVE_ADDR) != SL_STATUS_OK) {
    DEBUGOUT("BOOT: Si70xx reset warning\n");
  }
  if (sl_si91x_si70xx_init(I2C, SI70XX_SLAVE_ADDR, SL_EID_FIRST_BYTE) != SL_STATUS_OK) {
    DEBUGOUT("BOOT: Si70xx EID1 warning\n");
  }
  if (sl_si91x_si70xx_init(I2C, SI70XX_SLAVE_ADDR, SL_EID_SECOND_BYTE) != SL_STATUS_OK) {
    DEBUGOUT("BOOT: Si70xx EID2 warning\n");
  }
  if (sl_si91x_si70xx_write_control_register(I2C, SI70XX_SLAVE_ADDR, SL_RH_T_USER_REG, USER_REG_1)
      != SL_STATUS_OK) {
    DEBUGOUT("BOOT: Si70xx user register warning\n");
  }
  DEBUGOUT("BOOT: Si70xx setup done\n");

  status = sl_si91x_veml6035_init(I2C, VEML6035_ADDR, false);
  if (status == SL_STATUS_OK) {
    veml_ok = true;
    DEBUGOUT("BOOT: VEML6035 ready\n");
  } else {
    DEBUGOUT("BOOT: VEML6035 init failed, Error Code: 0x%lx\n", (unsigned long)status);
  }
}

/*******************************************************************************
 * Microphone setup - same call as the working Silicon Labs mic example
 ******************************************************************************/
static void mic_setup(void)
{
  sl_status_t status = sl_si91x_mic_init(MIC_SAMPLE_RATE, MIC_N_CHANNELS);
  if (status != SL_STATUS_OK) {
    DEBUGOUT("BOOT: Microphone init failed, Error Code: 0x%lx\n", (unsigned long)status);
    return;
  }
  mic_ok = true;
  DEBUGOUT("BOOT: Microphone ready\n");
}

/*******************************************************************************
 * Record one short block (about 12 ms) and return the louder channel in dB
 ******************************************************************************/
static bool mic_read_level(float *level)
{
  float spl_0   = 0;
  float spl_1   = 0;
  uint32_t wait = 0;

  if (sl_si91x_mic_get_n_samples(mic_buffer, MIC_SAMPLE_BUFFER_SIZE) != SL_STATUS_OK) {
    return false;
  }
  while (!sl_si91x_mic_sample_buffer_ready()) {
    if (++wait > MIC_WAIT_LIMIT) {
      sl_si91x_mic_stop();
      return false;
    }
  }
  sl_si91x_mic_calculate_sound_level(&spl_0, (int32_t *)mic_buffer, MIC_SAMPLE_BUFFER_SIZE, 0);
  sl_si91x_mic_calculate_sound_level(&spl_1, (int32_t *)mic_buffer, MIC_SAMPLE_BUFFER_SIZE, 1);
  sl_si91x_mic_stop();

  *level = (spl_0 > spl_1) ? spl_0 : spl_1;
  return true;
}

void icm40627_example_process_action(void)
{
  sl_status_t status;
  uint32_t humidity   = 0;
  int32_t temperature = 0;
  float lux           = -1.0f;
  float snd           = 0.0f;
  bool snd_valid      = false;
  float accel[3]      = { 0.0f, 0.0f, 0.0f };
  float gyro[3]       = { 0.0f, 0.0f, 0.0f };

  if (delay_timeout != true) {
    return;
  }
  delay_timeout = false;

  if (i2c_ok) {
    status = sl_si91x_si70xx_measure_rh_and_temp(I2C, SI70XX_SLAVE_ADDR, &humidity, &temperature);
    if (status != SL_STATUS_OK) {
      humidity    = 0;
      temperature = 0;
    }
  }

  if (veml_ok) {
    if (sl_si91x_veml6035_get_als_lux(I2C, VEML6035_ADDR, &lux) != SL_STATUS_OK) {
      lux = -1.0f;
    }
  }

  if (imu_ok) {
    if (sl_si91x_icm40627_get_accel_data(ssi_driver_handle, accel) != SL_STATUS_OK) {
      accel[0] = accel[1] = accel[2] = 0.0f;
    }
    if (sl_si91x_icm40627_get_gyro_data(ssi_driver_handle, gyro) != SL_STATUS_OK) {
      gyro[0] = gyro[1] = gyro[2] = 0.0f;
    }
  }

  if (mic_ok) {
    snd_valid = mic_read_level(&snd);
  }

  DEBUGOUT("{\"t\":%ld,\"h\":%ld,\"lux\":%ld,", (long)temperature, (long)humidity, (long)lux);
  if (snd_valid) {
    DEBUGOUT("\"snd\":%0.2f,", snd);
  }
  DEBUGOUT("\"ax\":%0.2f,\"ay\":%0.2f,\"az\":%0.2f,", accel[0], accel[1], accel[2]);
  DEBUGOUT("\"gx\":%0.2f,\"gy\":%0.2f,\"gz\":%0.2f}\n", gyro[0], gyro[1], gyro[2]);
}

static void on_timeout_timer1(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void)&handle;
  (void)&data;
  delay_timeout = true;
}

static void i2c_leader_callback(sl_i2c_instance_t i2c_instance, uint32_t status)
{
  (void)i2c_instance;
  (void)status;
}

static void delay_ms(uint32_t ms)
{
  for (uint32_t x = 0; x < 4600 * ms; x++) {
    __NOP();
  }
}

static sl_status_t enable_icm40627(bool connect)
{
  sl_status_t status;
  if (sl_si91x_gpio_driver_get_uulp_npss_pin(SENSOR_ENABLE_GPIO_PIN) != 1) {
    status = sl_si91x_gpio_driver_enable_clock((sl_si91x_gpio_select_clock_t)ULPCLK_GPIO);
    if (status != SL_STATUS_OK) {
      return status;
    }
    if (connect) {
      status = sl_si91x_gpio_driver_set_uulp_npss_pin_mux(SENSOR_ENABLE_GPIO_PIN, NPSS_GPIO_PIN_MUX_MODE1);
      if (status != SL_STATUS_OK) {
        return status;
      }
      status =
        sl_si91x_gpio_driver_set_uulp_npss_direction(SENSOR_ENABLE_GPIO_PIN, (sl_si91x_gpio_direction_t)GPIO_OUTPUT);
      if (status != SL_STATUS_OK) {
        return status;
      }
      status = sl_si91x_gpio_driver_set_uulp_npss_pin_value(SENSOR_ENABLE_GPIO_PIN, SET);
      if (status != SL_STATUS_OK) {
        return status;
      }
    } else {
      status = sl_si91x_gpio_driver_set_uulp_npss_pin_value(SENSOR_ENABLE_GPIO_PIN, CLR);
      if (status != SL_STATUS_OK) {
        return status;
      }
    }
  }
  return SL_STATUS_OK;
}
