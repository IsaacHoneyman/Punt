#pragma once

struct limine_module_response;
struct limine_file;

namespace Module {

void init(const limine_module_response* limineModuleResponse);
const limine_file* find(const char* name);

}