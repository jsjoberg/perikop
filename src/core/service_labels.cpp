#include "core/model.hpp"
#include <algorithm>
#include <charconv>
#include <map>
#include <numeric>
namespace ortho {
std::string service_label(const std::string& service) {
    static const std::map<std::string, std::string> names = {
        {"Epistle", "Epistel"},
        {"Gospel", "Evangelium"},
        {"Vespers", "Vesper"},
        {"Vespers Gospel", "Vesper, evangelium"},
        {"Matins", "Ortros"},
        {"Matins Gospel", "Ortros, evangelium"},
        {"Matins Epistle", "Ortros, epistel"},
        {"Great Blessing of Waters", "Stora vattenvälsignelsen"},
        {"Cross Procession", "Korsprocession"}};
    if (const auto it = names.find(service); it != names.end())
        return it->second;
    int number = 0;
    const auto parsed = std::from_chars(service.data(), service.data() + service.size(), number);
    if (parsed.ec == std::errc{}) {
        if (service.find("Hour") != std::string::npos) {
            static const std::map<int, std::string> hours = {
                {1, "Första timmen"}, {3, "Tredje timmen"}, {6, "Sjätte timmen"}, {9, "Nionde timmen"}};
            auto label = hours.contains(number) ? hours.at(number) : std::to_string(number) + ":e timmen";
            if (service.ends_with("Prophecy"))
                label += ", profetia";
            if (service.ends_with("Epistle"))
                label += ", epistel";
            if (service.ends_with("Gospel"))
                label += ", evangelium";
            return label;
        }
        if (service.ends_with("Matins Gospel"))
            return "Ortros, evangelium " + std::to_string(number);
        if (service.ends_with("Passion Gospel"))
            return "Passionsevangelium " + std::to_string(number);
    }
    return service;
}
namespace {
std::string kind_label(ReadingKind kind) {
    switch (kind) {
    case ReadingKind::MorningPsalm:
        return "Morgon";
    case ReadingKind::Epistle:
        return "Epistel";
    case ReadingKind::Gospel:
        return "Evangelium";
    case ReadingKind::OldTestament:
        return "Gamla testamentet";
    case ReadingKind::Vespers:
        return "Vesper";
    case ReadingKind::EveningPsalm:
        return "Kväll";
    case ReadingKind::Matins:
        return "Ortros";
    case ReadingKind::Hours:
        return "Timböner";
    case ReadingKind::OtherService:
        return "Gudstjänst";
    }
    return {};
}
} // namespace
std::string reading_label(const Reading& reading) {
    auto label = reading.service.empty() ? kind_label(reading.kind) : service_label(reading.service);
    // "Composite" names no occasion; the reading's own references show that it is composed.
    if (!reading.occasion.empty() && reading.occasion != "Composite")
        label += ", " + swedish_title(reading.occasion).value_or(reading.occasion);
    return label;
}
std::vector<std::size_t> home_order(const std::vector<Reading>& readings) {
    std::vector<std::size_t> order(readings.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, {}, [&](std::size_t i) {
        const auto& service = readings[i].service;
        return service == "Epistle" ? 0 : service == "Gospel" ? 1 : 2;
    });
    return order;
}
} // namespace ortho
