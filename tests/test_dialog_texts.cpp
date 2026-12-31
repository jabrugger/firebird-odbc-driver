// The texts of the DSN dialog are found by position: the entry at position N of
// each language must be the one with the id N.
#include <gtest/gtest.h>

#include "../OdbcJdbcSetup/resource.h"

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
};

} // namespace

TEST(DialogTextsTest, EveryTextIsAtThePositionOfItsId)
{
    for (const Table &language : languages)
    {
        for (int id = 0; id <= IDS_ABOUT_FORK_PAGE; ++id)
        {
            SCOPED_TRACE(testing::Message() << "language " << std::hex << language.userLCID
                                            << std::dec << ", id " << id);
            ASSERT_EQ(language.table[id].id, id);
            ASSERT_NE(language.table[id].string, nullptr);
            EXPECT_STRNE(language.table[id].string, "");
        }
        EXPECT_EQ(language.table[IDS_ABOUT_FORK_PAGE + 1].string, nullptr);
    }
}
