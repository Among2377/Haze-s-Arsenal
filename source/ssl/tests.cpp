#include "Policy.h"
#include "PreparationPolicy.h"
#include <cassert>
#include <limits>

int main()
{
    using namespace HazeSSLNativePolicy;
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto inf = std::numeric_limits<float>::infinity();
    assert(!ValidActorValue(5) && ValidActorValue(6) && ValidActorValue(23) && !ValidActorValue(24));
    assert(!ValidActorValue(std::numeric_limits<int>::min()));
    assert(ValidThreshold(15.0F, 218.2534942626953F));
    assert(ValidThreshold(1.0F, std::numeric_limits<float>::min()));
    assert(ValidThreshold(100.0F, 100.0F));
    assert(!ValidThreshold(0.0F, 100.0F) && !ValidThreshold(101.0F, 100.0F));
    assert(!ValidThreshold(nan, 100.0F) && !ValidThreshold(15.0F, nan));
    assert(!ValidThreshold(15.0F, 0.0F) && !ValidThreshold(15.0F, -1.0F));
    assert(!ValidThreshold(inf, 100.0F) && !ValidThreshold(15.0F, inf));
    assert(SafeMultiplier(0.0F) && SafeMultiplier(0.01F) && SafeMultiplier(1.05F));
    assert(!SafeMultiplier(-0.01F) && !SafeMultiplier(nan) && !SafeMultiplier(inf));
    struct SkillCache {
        float level;
        float xp;
        float levelThreshold;
    };
    // Actual Fix2 failure: first rank changed BaseSneak15->16 and the next
    // threshold, while the cache's first/raw field stayed15. The production
    // query policy must still return the exact current cache threshold.
    SkillCache staleInitialField{15.0F, 0.0F, 231.43048095703125F};
    assert(staleInitialField.level != 16.0F);
    assert(ReadCachedThreshold(16.0F, staleInitialField) == 231.43048095703125F);
    const float nextThresholds[] = {245.41384887695312F, 260.20111083984375F,
                                    275.7900085449219F, 292.1783447265625F};
    for (int i = 0; i < 4; ++i) {
        staleInitialField.levelThreshold = nextThresholds[i];
        assert(ReadCachedThreshold(static_cast<float>(17 + i), staleInitialField) == nextThresholds[i]);
        assert(staleInitialField.level == 15.0F);
    }
    assert(ReadCachedThreshold(nan, staleInitialField) == -1.0F);
    assert(ReadCachedThreshold(inf, staleInitialField) == -1.0F);
    assert(ReadCachedThreshold(0.0F, staleInitialField) == -1.0F);
    assert(ReadCachedThreshold(101.0F, staleInitialField) == -1.0F);
    staleInitialField.levelThreshold = inf;
    assert(ReadCachedThreshold(16.0F, staleInitialField) == -1.0F);
    staleInitialField.levelThreshold = nan;
    assert(ReadCachedThreshold(16.0F, staleInitialField) == -1.0F);
    staleInitialField.levelThreshold = 0.0F;
    assert(ReadCachedThreshold(16.0F, staleInitialField) == -1.0F);
    // Actual new-game failure: valid level20/XP0 but threshold cache0.
    using namespace HazeSSLPreparationPolicy;
    assert(!SkillReady(20.0F,20.0F,0.0F,0.0F));
    assert(SkillReady(20.0F,20.0F,0.0F,688.71343994140625F));
    // Zero at CurrentAV>=100 is intentional engine behavior, not corruption.
    assert(SkillReady(100.0F,100.0F,0.0F,0.0F));
    assert(SkillReady(20.0F,105.0F,0.0F,0.0F));
    assert(!SkillReady(20.0F,105.0F,0.0F,688.0F));
    assert(!SkillReady(20.0F,99.9F,0.0F,0.0F));
    assert(!SkillReady(0.0F,20.0F,0.0F,200.0F));
    assert(!SkillReady(101.0F,20.0F,0.0F,200.0F));
    assert(!SkillReady(nan,20.0F,0.0F,200.0F));
    assert(!SkillReady(20.0F,nan,0.0F,200.0F));
    assert(!SkillReady(20.0F,-1.0F,0.0F,200.0F));
    assert(!SkillReady(20.0F,20.0F,nan,200.0F));
    assert(!SkillReady(20.0F,20.0F,-1.0F,200.0F));
    assert(!SkillReady(20.0F,20.0F,0.0F,nan));
    assert(!SkillReady(20.0F,20.0F,0.0F,inf));
    assert(!CapReady(0.0F) && !CapReady(-1.0F) && !CapReady(nan) && !CapReady(inf));
    assert(CapReady(49.1860466003418F));
    // batched base skill read matches Papyrus "Float as Int".
    {
        using HazeSSLNativePolicy::BaseSkillInt;
        assert(BaseSkillInt(15.0F) == 15 && BaseSkillInt(15.99F) == 15 && BaseSkillInt(100.0F) == 100);
        assert(BaseSkillInt(0.0F) == 0 && BaseSkillInt(-0.5F) == 0 && BaseSkillInt(-1.5F) == -1);
        assert(BaseSkillInt(nan) == -1 && BaseSkillInt(inf) == -1 && BaseSkillInt(-inf) == -1);
        assert(BaseSkillInt(3.0e9F) == -1);
    }
    return 0;
}
