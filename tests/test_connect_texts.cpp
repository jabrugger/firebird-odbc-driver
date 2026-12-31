// The same for the texts of the dialog that asks for user and password.
#include <gtest/gtest.h>
#include <string>

#include "../resource.h"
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
#include "../Res/resource.en"
,
#include "../Res/resource.ru"
,
#include "../Res/resource.uk"
,
#include "../Res/resource.es"
,
#include "../Res/resource.it"
,
#include "../Res/resource.de"
,
#include "../Res/resource.fr"
,
#include "../Res/resource.pt"
,
#include "../Res/resource.id"
,
#include "../Res/resource.zh"
,
#include "../Res/resource.ja"
,
#include "../Res/resource.hi"
,
#include "../Res/resource.bn"
,
#include "../Res/resource.ar"
,
#include "../Res/resource.ur"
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

TEST(ConnectTextsTest, EveryTextIsAtThePositionOfItsId)
{
    checkTables(languages, IDS_STATIC_ROLE);
}
