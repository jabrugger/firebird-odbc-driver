// The texts of the DSN dialog are found by position: the entry at position N of
// each language must be the one with the id N. Also the choice of the language.
#include <gtest/gtest.h>
#include <string>

#include "../OdbcJdbcSetup/resource.h"
#include "../DialogLanguage.h"

namespace {

struct Table
{
    int userLCID;
    struct
    {
        int id;
        const char *string;
    } table[128];
};

const Table languages[] =
{
#include "../OdbcJdbcSetup/res/resource.en"
,
#include "../OdbcJdbcSetup/res/resource.ru"
,
#include "../OdbcJdbcSetup/res/resource.uk"
,
#include "../OdbcJdbcSetup/res/resource.es"
,
#include "../OdbcJdbcSetup/res/resource.it"
,
#include "../OdbcJdbcSetup/res/resource.de"
,
#include "../OdbcJdbcSetup/res/resource.fr"
,
#include "../OdbcJdbcSetup/res/resource.pt"
,
#include "../OdbcJdbcSetup/res/resource.ja"
,
#include "../OdbcJdbcSetup/res/resource.cs"
,
#include "../OdbcJdbcSetup/res/resource.tr"
};

// The "%s" and "%d" of a text, in their order.
std::string placeholders(const char *text)
{
    std::string result;
    for (; *text; ++text)
        if (text[0] == '%' && (text[1] == 's' || text[1] == 'd'))
            result += text[1];
    return result;
}

void checkTables(const Table (&tables)[11], int last)
{
    for (const Table &language : tables)
    {
        SCOPED_TRACE(testing::Message() << "language " << std::hex << language.userLCID);

        // The dialogs find a translation by this number.
        if (language.userLCID != 0x0009)    // English is what is in the code
            EXPECT_EQ(translationLCID(language.userLCID), language.userLCID);

        for (int id = 0; id <= last; ++id)
        {
            SCOPED_TRACE(testing::Message() << "id " << id);
            ASSERT_EQ(language.table[id].id, id);
            ASSERT_NE(language.table[id].string, nullptr);
            EXPECT_STRNE(language.table[id].string, "");
            EXPECT_EQ(placeholders(language.table[id].string), placeholders(tables[0].table[id].string));
        }
        EXPECT_EQ(language.table[last + 1].string, nullptr);
    }
}

} // namespace

TEST(DialogTextsTest, EveryTextIsAtThePositionOfItsId)
{
    checkTables(languages, IDS_ABOUT_FORK_PAGE);
}

TEST(DialogTextsTest, TheLanguageOfTheUserPicksItsTranslation)
{
    const struct { int locale; int translation; } cases[] =
    {
        { 0x2c0a, 0x040a }, { 0x540a, 0x040a },     // es-AR, es-US
        { 0x0810, 0x0410 },                         // it-CH
        { 0x0819, 0x0419 },                         // ru-MD
        { 0x0c0c, 0x040c }, { 0x0c07, 0x0407 },     // fr-CA, de-AT
        { 0x0416, 0x0416 }, { 0x0816, 0x0416 },     // pt-BR, pt-PT
        { 0x0411, 0x0411 }, { 0x0405, 0x0405 },     // ja-JP, cs-CZ
        { 0x041f, 0x041f },                         // tr-TR
        { 0x2040a, 0x040a },                        // with a sort order
    };
    for (const auto &entry : cases)
        EXPECT_EQ(translationLCID(entry.locale), entry.translation) << std::hex << entry.locale;

    // Without a translation: Chinese, Dutch, Arabic, English.
    for (int locale : { 0x0804, 0x0413, 0x0401, 0x0409 })
        EXPECT_EQ(translationLCID(locale), locale) << std::hex << locale;
}
