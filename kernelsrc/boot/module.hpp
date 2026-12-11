#pragma once
#include "lib/types.hpp"

struct limine_module_response;
struct limine_file;

namespace Module {

void init(const limine_module_response* limineModuleResponse);
const limine_file* find(const char* name);
usize count();
const limine_file* get(usize i);

}