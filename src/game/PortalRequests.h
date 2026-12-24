// Super Meat World's site: what the game asks it and what comes back.
//
// Every question is a form POST to http://team-meat.com/getLevel.php, and
// every answer a small XML document whose values are "value" attributes:
//
//   <levels>
//       <level>
//           <level_id value="5565"/> <levelname value="base64"/> ...
//           <level_data>base64 of the .smbl file</level_data>
//
// The first question ("auth") gives a token that all others carry. See
// docs/SUPER_MEAT_WORLD.md for the whole list.
#pragma once

#include <stdint.h>
#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace SMB_1 {

// An element of an answer (the original uses the APR's XML reader).
struct XmlElement
{
    std::string name;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::string text;
    std::vector<XmlElement> children;

    const XmlElement* Child(const char* childName) const;
    // The "value" attribute of child `childName` ("" / 0 when there is none).
    std::string Value(const char* childName) const;
    int         IntValue(const char* childName) const;
    float       FloatValue(const char* childName) const;
};
bool Xml_Parse(const std::string& text, XmlElement* root);

// 0x0045dcc0: `text` out of base64 (spaces and line breaks are skipped).
std::string Base64_Decode(const std::string& text);

// A question on its way (0x8 bytes: the answer and its state).
class PortalRequest
{
public:
    typedef std::vector<std::pair<const char*, std::string>> Form;
    typedef std::shared_ptr<PortalRequest> Ref;

    // 0x0045ea60 / 0x0045ef50: asks on a thread of its own.
    static Ref Send(const Form& form);

    bool Finished() const { return m_state != 0; }
    bool Succeeded() const { return m_state == 1; }
    // 0x0044c490: until it is answered.
    void Wait() const;
    // The answer, once it succeeded.
    const XmlElement& Reply() const { return m_reply; }

private:
    void Run(Form form);

    std::atomic<int> m_state{ 0 };   // +0x04 0 waiting, 1 answered, 2 failed
    XmlElement       m_reply;        // +0x00
};

// The game's questions. `start` counts entries from 0 (ten a page);
// `order` is 1 name, 2 fun, 3 difficulty (0 as uploaded), `reversed` 1 the
// other way round.
PortalRequest::Ref Portal_AskChapter(int chapterId);                         // 0x0045e1d0
PortalRequest::Ref Portal_AskChapterLevels(int chapterId);                   // 0x0045e320
PortalRequest::Ref Portal_AskChapterList(int start, int order, int reversed);   // 0x0045e3c0
PortalRequest::Ref Portal_AskChapterSearch(int start, const std::string& text);   // 0x0045e270
PortalRequest::Ref Portal_AskRecommendedChapters(int start);                 // 0x0045e9c0
PortalRequest::Ref Portal_AskFeaturedChapters();                             // 0x0045e550
PortalRequest::Ref Portal_AskFeaturedLevels();                               // 0x0045e5b0
PortalRequest::Ref Portal_AskLevel(int levelId);                             // 0x0045e690
PortalRequest::Ref Portal_AskLevelList(int start, int order, int reversed);     // 0x0045e7e0
PortalRequest::Ref Portal_AskLevelSearch(int start, const std::string& text);   // 0x0045e730
PortalRequest::Ref Portal_AskUnknownChapter(float difficulty);               // 0x0045ec30
// 0x0045f3b0: the only one that changes something on the site: a level was
// finished, with the deaths it took (1..5) and the player's rating. Only
// with -smwstats on the command line (see g_portalSendStats).
PortalRequest::Ref Portal_SendLevelStats(int levelId, int didRating, int funRating, int weightedDeaths);

// Not in the original, which always tells the site: 1 when the game was
// started with -smwstats. The levels, their counts and their ratings are
// everybody's, so this build only reads them unless asked to.
extern int g_portalSendStats;

// 0x0050ed00: whether `data` is a level file this version can load. The
// original checks the "TEND" at the end; as the files are strangers', this
// also checks that all of it can be read and that the palette exists.
bool Portal_CheckLevel(const std::string& data);

} // namespace SMB_1
