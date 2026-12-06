// Exports days of the Antiochian new-calendar lectionary for the bot5 Telegram bot,
// as the home screen shows them, with the text read-aloud would read. Output is TSV:
//   day      <date> <title>
//   reading  <label> <reference> <key>       key is empty for a composite reading
//   verse    <key> <source> <chapter:verse> <text>   once per key, in reading order
// Usage: ortho-bot-export corpus.db srb2026.db|- first-date days
#include "core/model.hpp"
#include "core/reading_display.hpp"
#include "core/source_preferences.hpp"
#include "speech/reading_speech.hpp"
#include "storage/database.hpp"
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
// The bot's text order: SRB26, then other Swedish, then English.
const std::vector<ortho::SourcePreference> sources{
    {"sv-srb2026", true}, {"sv1917", true}, {"en-lxx2012", true}, {"en-web", true}};

std::string field(const std::string& text) {
    if (text.find_first_of("\t\n") != std::string::npos)
        throw std::runtime_error("Tab or newline in exported text: " + text);
    return text;
}

std::string passage_key(const std::vector<ortho::Passage>& passages) {
    std::string key;
    for (const auto& p : passages) {
        if (!key.empty())
            key += '|';
        key += p.book + '_' + std::to_string(p.first.chapter * 1000 + p.first.verse) + p.first.suffix + '_' +
               std::to_string(p.last.chapter * 1000 + p.last.verse) + p.last.suffix;
    }
    return key;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 5) {
            std::cerr << "usage: ortho-bot-export corpus.db srb2026.db|- first-date days\n";
            return 2;
        }
        ortho::CorpusDb corpus(argv[1]);
        if (std::string(argv[2]) != "-")
            corpus.load_imported(argv[2]);
        ortho::Lectionary calendar(corpus);
        const auto start = ortho::parse_date(argv[3]).value();
        const auto lexicon = [&](const std::string& language) {
            return corpus.pronunciations(language);
        };
        const auto source = [&](const ortho::Reading&, const std::string& book, int chapter) {
            return ortho::preferred_source(
                sources, ortho::chapter_sources(corpus, ortho::osb_reference, book, chapter));
        };
        std::set<std::string> exported;
        for (int i = 0; i < std::stoi(argv[4]); ++i) {
            // The Antiochian side of the home screen alone, without the Greek order beside it.
            auto day = calendar.service_readings_for(ortho::shift_date(start, i), ortho::CalendarStyle::New,
                                                     ortho::Tradition::Antiochian);
            ortho::combine_services(day.readings);
            std::cout << "day\t" << ortho::date_iso(day.day.civil_date) << '\t' << field(day.day.cycle_title)
                      << '\n';
            for (const auto index : ortho::home_order(day.readings)) {
                auto reading = day.readings[index];
                const auto label = field(ortho::reading_label(reading));
                if (!reading.can_open()) {
                    std::cout << "reading\t" << label << '\t' << field(reading.citation) << "\t\n";
                    continue;
                }
                const auto passages = corpus.localize(reading).segments();
                const auto key = passage_key(passages);
                std::cout << "reading\t" << label << '\t'
                          << field(ortho::passage_label(corpus, passages, true)) << '\t' << key << '\n';
                if (!exported.insert(key).second)
                    continue;
                for (const auto& verse : ortho::reading_speech(corpus, {reading}, lexicon, source))
                    std::cout << "verse\t" << key << '\t'
                              << source(reading, verse.cue->book, verse.cue->verse.chapter) << '\t'
                              << verse.cue->verse.chapter << ':' << verse.cue->verse.verse
                              << verse.cue->verse.suffix << '\t' << field(verse.display_text) << '\n';
            }
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
