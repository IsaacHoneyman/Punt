#include "boot/module.hpp"
#include "drivers/serial.hpp"
#include "boot/limine/limine.h"
#include "lib/string.hpp"
#include "lib/types.hpp"

static const limine_module_response* moduleInfo;

void Module::init(const limine_module_response* response) {
    moduleInfo = response;
    if (!moduleInfo) {
        Serial::writeF("No modules\n");
        return;
    }
    for (usize i = 0; i < moduleInfo->module_count; ++i) {
        limine_file* m = moduleInfo->modules[i];
        if (!m) Serial::writeF("Missing module ", i, "\n");
        else Serial::writeF("Module ", m->path, " at ", Hex{reinterpret_cast<u64>(m->address), 16}, " of size ", Hex{m->size, 16}, " loaded\n");            
    }

}

const limine_file* Module::find(const char* name) {
    if (!moduleInfo) return nullptr;

    for (usize i = 0; i < moduleInfo->module_count; ++i) {
        limine_file* m = moduleInfo->modules[i];
        if (m && String::equals(name, String::afterLast(m->path))) return m;
    }

    return nullptr;
}

usize Module::count() { return moduleInfo ? moduleInfo->module_count : 0; }

const limine_file* Module::get(usize i) { return i < count() ? moduleInfo->modules[i] : nullptr; }
