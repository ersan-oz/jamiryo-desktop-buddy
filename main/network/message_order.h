#pragma once
#include <cstddef>

// HA request IDs contain a UTC timestamp with microseconds. Compare their
// canonical digits, so legacy/unprefixed and current m-prefixed IDs agree.
constexpr const char *message_id_digits(const char *id)
{
    if (!id) return nullptr;
    if (*id == 'm') ++id;
    for (unsigned i=0;i<20;++i) if (id[i] < '0' || id[i] > '9') return nullptr;
    return id[20] == 0 ? id : nullptr;
}
constexpr bool message_is_newer(const char *incoming, const char *claimed)
{
    const char *a=message_id_digits(incoming);
    if (!a) return false;
    if (!claimed || !*claimed) return true;
    const char *b=message_id_digits(claimed);
    if (!b) return false; // Corrupt stored state cannot authorize an action.
    for (unsigned i=0;i<20;++i) {
        if (a[i] != b[i]) return a[i] > b[i];
    }
    return false;
}
constexpr bool message_order_self_test()
{
    constexpr const char *a="m20261210120000000001", *b="m20261210120000000002";
    return message_is_newer(a,"") && message_is_newer(b,a)
        && !message_is_newer(a,a) && !message_is_newer(a,b)
        && !message_is_newer("20261210120000000001",a)
        && !message_is_newer(a,"20261210120000000001")
        && message_is_newer(b,"20261210120000000001")
        && !message_is_newer("m2026121012000000000x",a)
        && !message_is_newer(b,"bad") && !message_is_newer(nullptr,a);
}
static_assert(message_order_self_test(), "Claiming A then B must reject replay of A, including legacy IDs");
