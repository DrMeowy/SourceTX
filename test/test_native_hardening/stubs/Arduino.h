#ifndef NATIVE_ARDUINO_H
#define NATIVE_ARDUINO_H

#include <stdint.h>

template <typename T>
constexpr T constrain(T value, T minimum, T maximum) {
    return value < minimum ? minimum : (value > maximum ? maximum : value);
}

#endif
