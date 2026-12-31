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
#include "../OdbcJdbcSetup/res/resource.id"
,
#include "../OdbcJdbcSetup/res/resource.zh"
,
#include "../OdbcJdbcSetup/res/resource.ja"
,
#include "../OdbcJdbcSetup/res/resource.hi"
,
#include "../OdbcJdbcSetup/res/resource.bn"
,
#include "../OdbcJdbcSetup/res/resource.ar"
,
#include "../OdbcJdbcSetup/res/resource.ur"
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

void checkTables(const Table (&tables)[15], int last)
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
        { 0x0804, 0x0804 }, { 0x1004, 0x0804 },     // zh-CN, zh-SG
        { 0x20804, 0x0804 },                        // zh-CN sorted by stroke
        { 0x0439, 0x0439 }, { 0x0445, 0x0445 }, { 0x0845, 0x0445 },    // hi-IN, bn-IN, bn-BD
        { 0x0c01, 0x0401 }, { 0x0820, 0x0420 },     // ar-EG, ur-IN
        { 0x0421, 0x0421 }, { 0x0411, 0x0411 },     // id-ID, ja-JP
    };
    for (const auto &entry : cases)
        EXPECT_EQ(translationLCID(entry.locale), entry.translation) << std::hex << entry.locale;

    // Without a translation: traditional Chinese, Dutch, English.
    for (int locale : { 0x0404, 0x0c04, 0x1404, 0x0413, 0x0409 })
        EXPECT_EQ(translationLCID(locale), locale) << std::hex << locale;

    EXPECT_TRUE(isRightToLeftLanguage(0x0401));
    EXPECT_TRUE(isRightToLeftLanguage(0x0420));
    EXPECT_FALSE(isRightToLeftLanguage(0x0439));
}
