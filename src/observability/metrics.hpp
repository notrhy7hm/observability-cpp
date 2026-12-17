#pragma once
#include <string>

void record(const std::string &route, unsigned status, double seconds);
std::string metrics(size_t active);
