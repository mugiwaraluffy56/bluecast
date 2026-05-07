#ifdef __APPLE__

#import <Foundation/Foundation.h>
#import <IOBluetooth/IOBluetooth.h>

#include "bluecast/bt.h"
#include "bluecast/log.h"

#include <string.h>
#include <pthread.h>

@interface BCBluetoothDelegate : NSObject
    <IOBluetoothDeviceInquiryDelegate>
@property (nonatomic, assign) bt_callbacks_t cbs;
- (void)deviceInquiryDeviceFound:(IOBluetoothDeviceInquiry *)sender
                          device:(IOBluetoothDevice *)device;
- (void)deviceInquiryComplete:(IOBluetoothDeviceInquiry *)sender
                        error:(IOReturn)error aborted:(BOOL)aborted;
@end

@implementation BCBluetoothDelegate

- (void)deviceInquiryDeviceFound:(IOBluetoothDeviceInquiry *)sender
                          device:(IOBluetoothDevice *)device {
    bt_device_t dev = {0};

    const BluetoothDeviceAddress *raw = [device getAddress];
    memcpy(dev.addr, raw->data, BT_ADDR_LEN);

    const char *name = [[device name] UTF8String];
    if (name) strncpy(dev.name, name, BT_NAME_MAX - 1);

    dev.rssi = [device rawRSSI];

    /* A2DP sink: audio headphones/speakers */
    BluetoothClassOfDevice cod = [device classOfDevice];
    uint32_t major = (cod >> 8) & 0x1F;
    dev.a2dp_sink = (major == 0x04); /* Audio/Video major class */

    LOG_DEBUG("CoreBluetooth: found %s rssi=%d", dev.name, dev.rssi);

    if (self.cbs.on_device_found)
        self.cbs.on_device_found(&dev, self.cbs.userdata);
}

- (void)deviceInquiryComplete:(IOBluetoothDeviceInquiry *)sender
                        error:(IOReturn)error aborted:(BOOL)aborted {
    if (error != kIOReturnSuccess)
        LOG_WARN("BT inquiry ended with error: %d", error);
    else
        LOG_INFO("BT inquiry complete");
}

@end

static struct {
    BCBluetoothDelegate         *delegate;
    IOBluetoothDeviceInquiry    *inquiry;
    bt_callbacks_t               cbs;
    pthread_t                    run_thread;
    bool                         running;
} g_cbt;

static void *runloop_thread(void *arg) {
    (void)arg;
    CFRunLoopRun();
    return NULL;
}

bc_err_t platform_bt_init(const bt_callbacks_t *cbs) {
    @autoreleasepool {
        if (cbs) g_cbt.cbs = *cbs;

        g_cbt.delegate = [[BCBluetoothDelegate alloc] init];
        g_cbt.delegate.cbs = g_cbt.cbs;

        g_cbt.inquiry = [IOBluetoothDeviceInquiry
            inquiryWithDelegate:g_cbt.delegate];
        if (!g_cbt.inquiry) {
            LOG_ERROR("failed to create IOBluetoothDeviceInquiry");
            return BC_ERR_INIT;
        }

        g_cbt.running = true;
        pthread_create(&g_cbt.run_thread, NULL, runloop_thread, NULL);
        LOG_INFO("CoreBluetooth initialized");
        return BC_OK;
    }
}

void platform_bt_deinit(void) {
    if (g_cbt.inquiry) {
        [g_cbt.inquiry stop];
        g_cbt.inquiry = nil;
    }
    if (g_cbt.running) {
        CFRunLoopStop(CFRunLoopGetMain());
        g_cbt.running = false;
        pthread_join(g_cbt.run_thread, NULL);
    }
    g_cbt.delegate = nil;
}

bc_err_t platform_bt_adapter_enable(void) {
    /* IOBluetooth has no programmatic power control — system manages it */
    return IOBluetoothHostController.defaultController ? BC_OK : BC_ERR_NODEV;
}

bc_err_t platform_bt_adapter_disable(void) {
    return BC_OK;
}

bc_err_t platform_bt_scan_start(uint32_t timeout_ms) {
    @autoreleasepool {
        g_cbt.inquiry.inquiryLength = (uint8_t)(timeout_ms / 1000);
        IOReturn ret = [g_cbt.inquiry start];
        if (ret != kIOReturnSuccess) {
            LOG_ERROR("inquiry start failed: %d", ret);
            return BC_ERR_IO;
        }
        return BC_OK;
    }
}

bc_err_t platform_bt_scan_stop(void) {
    @autoreleasepool {
        [g_cbt.inquiry stop];
        return BC_OK;
    }
}

static IOBluetoothDevice *get_device(const bt_addr_t addr) {
    BluetoothDeviceAddress bda;
    memcpy(bda.data, addr, BT_ADDR_LEN);
    return [IOBluetoothDevice deviceWithAddress:&bda];
}

bc_err_t platform_bt_connect(const bt_addr_t addr) {
    @autoreleasepool {
        IOBluetoothDevice *dev = get_device(addr);
        if (!dev) return BC_ERR_NODEV;
        IOReturn ret = [dev openConnection];
        return (ret == kIOReturnSuccess) ? BC_OK : BC_ERR_CONNECT;
    }
}

bc_err_t platform_bt_disconnect(const bt_addr_t addr) {
    @autoreleasepool {
        IOBluetoothDevice *dev = get_device(addr);
        if (!dev) return BC_ERR_NODEV;
        IOReturn ret = [dev closeConnection];
        return (ret == kIOReturnSuccess) ? BC_OK : BC_ERR_CONNECT;
    }
}

bc_err_t platform_bt_pair(const bt_addr_t addr) {
    @autoreleasepool {
        IOBluetoothDevice *dev = get_device(addr);
        if (!dev) return BC_ERR_NODEV;

        IOBluetoothDevicePair *pair = [IOBluetoothDevicePair pairWithDevice:dev];
        IOReturn ret = [pair start];
        return (ret == kIOReturnSuccess) ? BC_OK : BC_ERR_CONNECT;
    }
}

bc_err_t platform_bt_unpair(const bt_addr_t addr) {
    @autoreleasepool {
        IOBluetoothDevice *dev = get_device(addr);
        if (!dev) return BC_ERR_NODEV;
        /* IOBluetooth has no public unpair API — close connection only */
        [dev closeConnection];
        return BC_OK;
    }
}

#endif /* __APPLE__ */
