#pragma once

#include "allocator.hpp"
#include <string>
using SharedString = std::basic_string<char, std::char_traits<char>, DpdkAllocator<char>>;