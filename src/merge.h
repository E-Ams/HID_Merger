// Keeps what every input interface is holding and merges it into one keyboard
// and one mouse. Runs entirely on core 1; results go out through output.h.
#pragma once

#include <stdbool.h>
#include <stdint.h>

void merge_init(void);

// Returns true if the interface has keyboard or mouse fields and is tracked.
bool merge_mount(uint8_t dev_addr, uint8_t instance, const uint8_t *desc, uint16_t len);

// Releases everything the interface was holding.
void merge_unmount(uint8_t dev_addr, uint8_t instance);

// Handles one input report, including its report ID byte if it has one.
void merge_report(uint8_t dev_addr, uint8_t instance, const uint8_t *report, uint16_t len);
