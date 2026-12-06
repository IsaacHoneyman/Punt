#include "boot/module.hpp"
#include "drivers/serial.hpp"
#include "kernel/panic.hpp"
#include "boot/limine/limine.h"
#include "lib/string.hpp"
#include "lib/types.hpp"

static const limine_module_response* moduleInfo;

void Module::init(const limine_module_response* response) {
    moduleInfo = response;
    if (!moduleInfo) {
        Serial::writeF("No modules");
        return;
    }
    for (usize i = 0; i < moduleInfo->module_count; ++i) {
        limine_file* m = moduleInfo->modules[i];
        if (!m) Serial::writeF("Missing module ", i, "\n");
        else { 
            Serial::writeF("Module ", m->path, " at ", Hex{reinterpret_cast<u64>(m->address), 16}, 
            " of size ", Hex{m->size, 16}, " loaded\n");
            
            u8* addr = static_cast<u8*>(m->address);
            if (addr[0] != 0x7F || addr[1] != 0x45 || addr[2] != 0x4C || addr[3] != 0x46)
                Serial::writeF("Module magic is invalid ", 
                Hex{addr[0], 2}, Hex{addr[1], 2}, Hex{addr[2], 2}, Hex{addr[3], 2}, "\n");
        }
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