// Fuzz the Vive tracker USB interrupt-report decoders (hardware/vive/src/vive_driver):
// light sync/sweep (7- and 9-sensor reports), IMU, buttons, the watchman packet decoder
// and OOTX lighthouse-frame reassembly (with its CRC check and calibration decode).
//
// The driver's libusb interrupt handler (vive_usb.c:interrupt_handler) hands each
// completed transfer to one of these decoders with the endpoint's fixed
// USB_INT_BUFF_LENGTH-byte buffer and the transfer's actual_length. This harness
// replays a sequence of such transfers on one freshly zeroed driver + tracker:
//   input := { type:u8  len:u8  bytes[len] }*
// type selects the endpoint kind (data_t), len is clamped to the buffer size, and the
// endpoint buffer is zeroed before each transfer is copied in (as a fresh libusb read
// of `len` bytes into the persistent endpoint buffer would leave stale bytes; zero is
// the deterministic choice).
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <vive/vive.h>
#include "vive_dev_tracker.h"
#include "vive_dev_watchman.h"

static void light_cb(tracker_t const* t, uint8_t lh, uint8_t axis, uint32_t st,
                     uint16_t n, light_t const* l) { (void)t; (void)lh; (void)axis; (void)st; (void)n; (void)l; }
static void imu_cb(tracker_t const* t, imu_t const* m) { (void)t; (void)m; }
static void button_cb(tracker_t const* t, button_t const* m) { (void)t; (void)m; }
static void lighthouse_cb(lighthouse_t const* l) { (void)l; }

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  driver_t* drv = (driver_t*)calloc(1, sizeof(driver_t));
  tracker_t* tr = (tracker_t*)calloc(1, sizeof(tracker_t));
  drv->light_cb = light_cb;
  drv->imu_cb = imu_cb;
  drv->button_cb = button_cb;
  drv->lighthouse_cb = lighthouse_cb;
  drv->trackers[0] = tr;
  drv->num_trackers = 1;
  tr->driver = drv;
  tr->type = USB_PROD_TRACKER_V2;
  endpoint_t* ep = &tr->endpoints[0];
  ep->tracker = tr;

  size_t off = 0;
  while (off + 2 <= size) {
    data_t type = (data_t)(data[off] % 5);
    size_t len = data[off + 1] % (USB_INT_BUFF_LENGTH + 1);
    off += 2;
    if (len > size - off) len = size - off;
    memset(ep->buffer, 0, sizeof(ep->buffer));
    memcpy(ep->buffer, data + off, len);
    off += len;
    ep->type = type;
    switch (type) {
    case DATA_IMU:      vive_dev_tracker_imu(tr, ep->buffer, (int32_t)len); break;
    case DATA_LIGHT_9:  vive_dev_tracker_light_9(tr, ep->buffer, (int32_t)len); break;
    case DATA_LIGHT_7:  vive_dev_tracker_light_7(tr, ep->buffer, (int32_t)len); break;
    case DATA_BUTTONS:  vive_dev_tracker_button(tr, ep->buffer, (int32_t)len); break;
    case DATA_WATCHMAN: vive_dev_watchman(tr, ep->buffer, (int32_t)len); break;
    }
  }
  free(tr);
  free(drv);
  return 0;
}
