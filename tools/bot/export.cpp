// Exports days of the Antiochian new-calendar lectionary for the bot5 Telegram bot,
// as the home screen shows them, with the text read-aloud would read. Output is TSV:
//   day      <date> <title>
//   reading  <label> <reference> <key>       key is empty for a composite reading
//   verse    <key> <source> <heading> <short> <chapter:verse> <text> <spoken>   once per key, in reading order
//   psalm    <number> <hebrew> <key>        each psalm of the Septuagint's Psalter, after the days, with its verses
// <heading> is the verse's run of passages from one book, with the book's full name ("Ordspråksboken 10:32–11:10"),
// and <short> the same run abbreviated ("Ords 10:32–11:10").
// A psalm's <number> is the Septuagint's, as in Perikop, and <hebrew> the same psalm in the Hebrew numbering of
// Swedish Bibles ("23", "9–10", "116:1–9"); empty for Psalm 151, which the Hebrew text lacks.
// <spoken> is the Swedish text as read-aloud gives it to eSpeak: each word it knows as ⟦eSpeak codes⟧,
// other words as text, punctuation as is. It is empty for verses in other languages.
// Usage: ortho-bot-export corpus.db srb2026.db|- speech-data first-date days
// speech-data is resources/speech, with read-aloud's Swedish lexicon.
#include "core/model.hpp"
#include "core/reading_display.hpp"
#include "core/source_preferences.hpp"
#include "speech/reading_speech.hpp"
#include "speech/swedish_text.hpp"
#include "storage/database.hpp"
#include <iostream>
#include <set>
#include <stdexcept>

namespace {
std::string field(const std::string& text) {
    if (text.find_first_of("\t\n") != std::string::npos)
        throw std::runtime_error("Tab or newline in exported text: " + text);
    return text;
}

std::string spoken(ortho::SwedishText& swedish, const std::string& speech_text) {
    std::string result;
    for (const auto& token : swedish.tokens(speech_text)) {
        if (!result.empty() && token.kind != ortho::SpeechToken::Kind::Punctuation)
            result += ' ';
        result += token.kind == ortho::SpeechToken::Kind::Phonemes ? "⟦" + token.text + "⟧" : token.text;
    }
    return result;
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
// Each run of consecutive passages from one book: the book and its full and short labels.
struct BookPart {
    std::string book, heading, short_label;
};

std::vector<BookPart> book_parts(const ortho::CorpusDb& corpus, const std::vector<ortho::Passage>& passages) {
    std::vector<BookPart> parts;
    std::vector<ortho::Passage> run;
    const auto close = [&] {
        parts.push_back({run.back().book, field(ortho::passage_label(corpus, run, false)),
                         field(ortho::passage_label(corpus, run, true))});
        run.clear();
    };
    for (const auto& p : passages) {
        if (!run.empty() && run.back().book != p.book)
            close();
        run.push_back(p);
    }
    if (!run.empty())
        close();
    return parts;
}
// The Hebrew numbering's chapters, or chapter and verses where a psalm is part of one: "9–10", "116:1–9".
std::string hebrew_label(const ortho::CorpusDb& corpus, const std::vector<ortho::Passage>& passages) {
    const auto& refs = corpus.coordinates("sv1917", "Ps");
    const auto whole = [&](const ortho::Passage& p) {
        const auto last = std::ranges::find_if(refs, [&](auto ref) {
            return ref.chapter > p.last.chapter;
        });
        return p.first.verse == 1 && last != refs.begin() && *(last - 1) == p.last;
    };
    if (passages.empty())
        return {};
    if (!std::ranges::all_of(passages, whole)) {
        const auto label = ortho::passage_label(corpus, passages, true);
        return label.substr(label.find(' ') + 1);
    }
    const auto first = passages.front().first.chapter, last = passages.back().last.chapter;
    return std::to_string(first) + (last != first ? "–" + std::to_string(last) : "");
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 6) {
            std::cerr << "usage: ortho-bot-export corpus.db srb2026.db|- speech-data first-date days\n";
            return 2;
        }
        ortho::CorpusDb corpus(argv[1]);
        if (std::string(argv[2]) != "-")
            corpus.load_imported(argv[2]);
        ortho::SwedishText swedish(argv[3]);
        ortho::Lectionary calendar(corpus);
        const auto start = ortho::parse_date(argv[4]).value();
        const auto lexicon = [&](const std::string& language) {
            return corpus.pronunciations(language);
        };
        // The bot's text order: SRB26, then other Swedish, then English.
        const std::vector<ortho::SourcePreference> sources{
            {"sv-srb2026", true}, {"sv1917", true}, {"en-lxx2012", true}, {"en-web", true}};
        const auto source = [&](const ortho::Reading&, const std::string& book, int chapter) {
            return ortho::preferred_source(
                sources, ortho::chapter_sources(corpus, ortho::osb_reference, book, chapter));
        };
        std::set<std::string> exported;
        const auto verses = [&](const ortho::Reading& reading, const std::vector<ortho::Passage>& passages,
                                const std::string& key) {
            const auto parts = book_parts(corpus, passages);
            std::size_t part = 0;
            for (const auto& verse : ortho::reading_speech(corpus, {reading}, lexicon, source)) {
                if (!verse.cue)
                    throw std::runtime_error("Read-aloud verse without a position in " + key);
                const auto& cue = *verse.cue;
                if (cue.book != parts[part].book && part + 1 < parts.size())
                    ++part;
                std::cout << "verse\t" << key << '\t' << source(reading, cue.book, cue.verse.chapter) << '\t'
                          << parts[part].heading << '\t' << parts[part].short_label << '\t'
                          << cue.verse.chapter << ':' << cue.verse.verse << cue.verse.suffix << '\t'
                          << field(verse.display_text) << '\t'
                          << (verse.language == "sv" ? field(spoken(swedish, verse.speech_text)) : "")
                          << '\n';
            }
        };
        for (int i = 0; i < std::stoi(argv[5]); ++i) {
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
                verses(reading, passages, key);
            }
        }
        const auto& psalter = corpus.coordinates(ortho::osb_reference, "Ps");
        for (int number = 1; number <= psalter.back().chapter; ++number) {
            const auto first = std::ranges::find_if(psalter, [&](auto ref) {
                return ref.chapter == number;
            });
            const auto end = std::ranges::find_if(first, psalter.end(), [&](auto ref) {
                return ref.chapter != number;
            });
            const std::vector<ortho::Passage> passages{{"Ps", *first, *(end - 1)}};
            ortho::Reading reading(ortho::ReadingKind::MorningPsalm, passages.front());
            reading.reference = ortho::osb_reference;
            const auto key = passage_key(passages);
            std::cout << "psalm\t" << number << '\t'
                      << hebrew_label(corpus, corpus.map_passage(ortho::osb_reference, "sv1917", passages.front()))
                      << '\t' << key << '\n';
            verses(reading, passages, key);
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
