#pragma once
#include "Arduino.h"
struct USBCDC : FakeUsb { explicit USBCDC(int) {} };
