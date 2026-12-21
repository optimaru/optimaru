#include "cs/score/calculation/tallies.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_map>

namespace cs {

namespace {

// Remaps one talk-tag family from the shared interned pool to dense
// 0..familySize-1 ids (per-slot occupancy tables are sized by the family,
// not the pool). Returns the family size (at least 1 so index arithmetic
// never multiplies by zero).
int densify(const std::vector<std::vector<int>>& poolIds, std::vector<std::vector<int>>& denseIds) {
    std::unordered_map<int, int> map;
    denseIds.assign(poolIds.size(), {});
    for (std::size_t i = 0; i < poolIds.size(); ++i) {
        denseIds[i].reserve(poolIds[i].size());
        for (int id : poolIds[i]) {
            auto it = map.find(id);
            if (it == map.end()) it = map.emplace(id, static_cast<int>(map.size())).first;
            denseIds[i].push_back(it->second);
        }
    }
    return std::max<int>(1, static_cast<int>(map.size()));
}

}  // namespace

void ConferenceTallies::reset(const ConferenceSchedule& solution) {
    schedule_ = &solution;
    slotCount_ = solution.timeslotCount();
    roomCount_ = solution.roomCount();
    talkCount_ = solution.talkCount();
    dayCount_ = solution.dayCount;
    const ConferenceSchedule& s = solution;

    // Dense per-family tag ids.
    themeDim_ = densify(s.talkThemeIds, themeD_);
    sectorDim_ = densify(s.talkSectorIds, sectorD_);
    audDim_ = densify(s.talkAudienceIds, audD_);
    contentDim_ = densify(s.talkContentIds, contentD_);
    mutexDim_ = densify(s.talkMutexIds, mutexD_);

    // Dense audience levels (ascending, so dense order == value order) and
    // languages.
    {
        std::vector<int> levels;
        levels.reserve(talkCount_);
        for (const Talk& talk : s.talks) levels.push_back(talk.audienceLevel);
        std::sort(levels.begin(), levels.end());
        levels.erase(std::unique(levels.begin(), levels.end()), levels.end());
        levelDim_ = std::max<int>(1, static_cast<int>(levels.size()));
        lvlD_.assign(talkCount_, 0);
        for (int i = 0; i < talkCount_; ++i) {
            lvlD_[i] = static_cast<int>(
                    std::lower_bound(levels.begin(), levels.end(), s.talks[i].audienceLevel) -
                    levels.begin());
        }

        std::unordered_map<int, int> langMap;
        langD_.assign(talkCount_, 0);
        for (int i = 0; i < talkCount_; ++i) {
            auto it = langMap.find(s.talkLanguageId[i]);
            if (it == langMap.end())
                it = langMap.emplace(s.talkLanguageId[i], static_cast<int>(langMap.size())).first;
            langD_[i] = it->second;
        }
        langDim_ = std::max<int>(1, static_cast<int>(langMap.size()));
    }

    // Sparse relations: talks per speaker, reverse prerequisite adjacency.
    spkTalks_.assign(s.speakers.size(), {});
    for (int i = 0; i < talkCount_; ++i) {
        for (int k : s.talkSpeakersSorted[i]) spkTalks_[static_cast<std::size_t>(k)].push_back(i);
    }
    prereqRev_.assign(talkCount_, {});
    for (int j = 0; j < talkCount_; ++j) {
        for (int i : s.talkPrereqSorted[j]) {
            if (i >= 0 && i < talkCount_ && i != j)
                prereqRev_[static_cast<std::size_t>(i)].push_back(j);
        }
    }
    seen_.assign(talkCount_, 0);
    epoch_ = 0;

    // popularTalksRoomSizeCost support: capacity classes and favorite-count
    // ranks.
    {
        capVal_.clear();
        capVal_.reserve(roomCount_);
        for (const Room& room : s.rooms) capVal_.push_back(room.capacity);
        std::sort(capVal_.begin(), capVal_.end());
        capVal_.erase(std::unique(capVal_.begin(), capVal_.end()), capVal_.end());
        capDim_ = static_cast<int>(capVal_.size());
        capCls_.assign(roomCount_, 0);
        for (int r = 0; r < roomCount_; ++r) {
            capCls_[r] = static_cast<int>(
                    std::lower_bound(capVal_.begin(), capVal_.end(), s.rooms[r].capacity) -
                    capVal_.begin());
        }

        std::vector<int> favs;
        favs.reserve(talkCount_);
        for (const Talk& talk : s.talks) favs.push_back(talk.favoriteCount);
        std::sort(favs.begin(), favs.end());
        favs.erase(std::unique(favs.begin(), favs.end()), favs.end());
        favDim_ = static_cast<int>(favs.size());
        favRank_.assign(talkCount_, 1);
        for (int i = 0; i < talkCount_; ++i) {
            favRank_[i] = 1 + static_cast<int>(std::lower_bound(favs.begin(), favs.end(),
                                                                s.talks[i].favoriteCount) -
                                               favs.begin());
        }
    }

    // Unary count tables, one count per tag constraint.
    slotTags_.assign(static_cast<std::size_t>(talkCount_) * slotCount_, TagCounts{});
    roomTags_.assign(static_cast<std::size_t>(talkCount_) * roomCount_, TagCounts{});
    unavailSpkCnt_.assign(static_cast<std::size_t>(talkCount_) * slotCount_, 0);
    slotCompat_.assign(static_cast<std::size_t>(talkCount_) * slotCount_, 0);
    roomCompat_.assign(static_cast<std::size_t>(talkCount_) * roomCount_, 0);
    for (int i = 0; i < talkCount_; ++i) {
        const Talk& talk = s.talks[i];
        const PreferenceTagIds& tp = s.talkPrefIds[i];
        for (int slot = 0; slot < slotCount_; ++slot) {
            const std::vector<int>& tags = s.slotTagIds[slot];
            const std::size_t at = static_cast<std::size_t>(i) * slotCount_ + slot;
            TagCounts& c = slotTags_[at];
            c.talkRequired = ScoreCalculator::missingCount(tp.requiredTimeslot, tags);
            c.talkProhibited = ScoreCalculator::overlappingCount(tp.prohibitedTimeslot, tags);
            c.talkPreferred = ScoreCalculator::missingCount(tp.preferredTimeslot, tags);
            c.talkUndesired = ScoreCalculator::overlappingCount(tp.undesiredTimeslot, tags);
            // The speaker tag counts iterate the raw speaker list.
            for (int k : talk.speakers) {
                const PreferenceTagIds& sp = s.speakerPrefIds[k];
                c.speakerRequired += ScoreCalculator::missingCount(sp.requiredTimeslot, tags);
                c.speakerProhibited +=
                        ScoreCalculator::overlappingCount(sp.prohibitedTimeslot, tags);
                c.speakerPreferred += ScoreCalculator::missingCount(sp.preferredTimeslot, tags);
                c.speakerUndesired += ScoreCalculator::overlappingCount(sp.undesiredTimeslot, tags);
            }
            int unavailable = 0;
            for (int k : s.talkSpeakersSorted[i]) {
                if (ScoreCalculator::speakerUnavailableAt(s, k, slot)) ++unavailable;
            }
            unavailSpkCnt_[at] = unavailable;
            slotCompat_[at] = ScoreCalculator::typeAllowsSlot(s, talk.talkType, slot) ? 1 : 0;
        }
        for (int room = 0; room < roomCount_; ++room) {
            const std::vector<int>& tags = s.roomTagIds[room];
            const std::size_t at = static_cast<std::size_t>(i) * roomCount_ + room;
            TagCounts& c = roomTags_[at];
            c.talkRequired = ScoreCalculator::missingCount(tp.requiredRoom, tags);
            c.talkProhibited = ScoreCalculator::overlappingCount(tp.prohibitedRoom, tags);
            c.talkPreferred = ScoreCalculator::missingCount(tp.preferredRoom, tags);
            c.talkUndesired = ScoreCalculator::overlappingCount(tp.undesiredRoom, tags);
            for (int k : talk.speakers) {
                const PreferenceTagIds& sp = s.speakerPrefIds[k];
                c.speakerRequired += ScoreCalculator::missingCount(sp.requiredRoom, tags);
                c.speakerProhibited += ScoreCalculator::overlappingCount(sp.prohibitedRoom, tags);
                c.speakerPreferred += ScoreCalculator::missingCount(sp.preferredRoom, tags);
                c.speakerUndesired += ScoreCalculator::overlappingCount(sp.undesiredRoom, tags);
            }
            roomCompat_[at] = ScoreCalculator::typeAllowsRoom(s, talk.talkType, room) ? 1 : 0;
        }
    }

    // Zero the assignment aggregates.
    const std::size_t S = static_cast<std::size_t>(slotCount_);
    slotCnt_.assign(S, 0);
    cellCnt_.assign(S * roomCount_, 0);
    themeCnt_.assign(S * themeDim_, 0);
    sectorCnt_.assign(S * sectorDim_, 0);
    audCnt_.assign(S * audDim_, 0);
    contentCnt_.assign(S * contentDim_, 0);
    mutexCnt_.assign(S * mutexDim_, 0);
    themeAudCnt_.assign(S * themeDim_ * audDim_, 0);
    themeCellCnt_.assign(S * roomCount_ * themeDim_, 0);
    contentLvlCnt_.assign(S * contentDim_ * levelDim_, 0);
    levelCnt_.assign(S * levelDim_, 0);
    langCnt_.assign(S * langDim_, 0);
    favCntBit_.assign(static_cast<std::size_t>(capDim_) * (favDim_ + 1), 0);
    favDurBit_.assign(static_cast<std::size_t>(capDim_) * (favDim_ + 1), 0);
    capTotalCnt_.assign(capDim_, 0);
    capTotalDur_.assign(capDim_, 0);

    crowdCnt_.assign(slotCount_, 0);
    speakerDayCnt_.assign(static_cast<std::size_t>(s.speakers.size()) * std::max(dayCount_, 1), 0);
    breakdown_ = Breakdown{};

    assign_.assign(talkCount_, -1);
    for (int i = 0; i < talkCount_; ++i) {
        if (s.talks[i].slotRoom >= 0) insert(i, s.talks[i].slotRoom);
    }
}

void ConferenceTallies::applyCrowdDelta(int slot, int newCount, int oldCount) {
    const std::int64_t dur = schedule_->slotDur[slot];
    const std::int64_t before = oldCount >= 3 ? oldCount * dur : 0;
    const std::int64_t after = newCount >= 3 ? newCount * dur : 0;
    breakdown_.crowdControlRiskCost += after - before;
}

std::int64_t ConferenceTallies::makespanUnitsOf(int speaker) const {
    const std::size_t base = static_cast<std::size_t>(speaker) * std::max(dayCount_, 1);
    int firstDay = -1;
    int lastDay = -1;
    for (int d = 0; d < dayCount_; ++d) {
        if (speakerDayCnt_[base + d] > 0) {
            if (firstDay < 0) firstDay = d;
            lastDay = d;
        }
    }
    if (firstDay < 0) return 0;
    const std::int64_t span = schedule_->daysSorted[lastDay] - schedule_->daysSorted[firstDay];
    return span > 1 ? (span - 1) * 8 * 60 : 0;
}

void ConferenceTallies::applySpeakerDays(int talk, int slot, int sign) {
    const ConferenceSchedule& s = *schedule_;
    if (s.talks[talk].speakers.empty()) return;
    const int day = s.slotDayIndex[slot];
    for (int k : s.talkSpeakersSorted[talk]) {
        const std::int64_t before = makespanUnitsOf(k);
        speakerDayCnt_[static_cast<std::size_t>(k) * std::max(dayCount_, 1) + day] += sign;
        breakdown_.speakerMakespanCost += makespanUnitsOf(k) - before;
    }
}

void ConferenceTallies::addUnaryUnits(int talk, int slot, int room, std::int64_t sign) {
    const ConferenceSchedule& s = *schedule_;
    Breakdown& b = breakdown_;
    const std::int64_t dur = s.slotDur[slot];
    const std::int64_t units = sign * dur;
    const std::size_t slotAt = static_cast<std::size_t>(talk) * slotCount_ + slot;
    const std::size_t roomAt = static_cast<std::size_t>(talk) * roomCount_ + room;
    const TagCounts& st = slotTags_[slotAt];
    const TagCounts& rt = roomTags_[roomAt];
    b.talkRequiredTimeslotTagsCost += st.talkRequired * units;
    b.talkProhibitedTimeslotTagsCost += st.talkProhibited * units;
    b.speakerRequiredTimeslotTagsCost += st.speakerRequired * units;
    b.speakerProhibitedTimeslotTagsCost += st.speakerProhibited * units;
    b.talkPreferredTimeslotTagsCost += st.talkPreferred * units;
    b.talkUndesiredTimeslotTagsCost += st.talkUndesired * units;
    b.speakerPreferredTimeslotTagsCost += st.speakerPreferred * units;
    b.speakerUndesiredTimeslotTagsCost += st.speakerUndesired * units;
    b.talkRequiredRoomTagsCost += rt.talkRequired * units;
    b.talkProhibitedRoomTagsCost += rt.talkProhibited * units;
    b.speakerRequiredRoomTagsCost += rt.speakerRequired * units;
    b.speakerProhibitedRoomTagsCost += rt.speakerProhibited * units;
    b.talkPreferredRoomTagsCost += rt.talkPreferred * units;
    b.talkUndesiredRoomTagsCost += rt.talkUndesired * units;
    b.speakerPreferredRoomTagsCost += rt.speakerPreferred * units;
    b.speakerUndesiredRoomTagsCost += rt.speakerUndesired * units;
    b.speakerUnavailabilityCost += unavailSpkCnt_[slotAt] * units;
    if (ScoreCalculator::roomUnavailableAt(s, room, slot)) b.roomUnavailabilityCost += units;
    const std::int64_t compatUnit = sign * std::max<std::int64_t>(dur, 1);
    if (!slotCompat_[slotAt]) b.talkTypeIncompatibilityCost += compatUnit;
    if (!roomCompat_[roomAt]) b.talkTypeIncompatibilityCost += compatUnit;
}

void ConferenceTallies::favAdd(int capClass, int rank, int cnt, std::int64_t dur) {
    const std::size_t base = static_cast<std::size_t>(capClass) * (favDim_ + 1);
    for (int idx = rank; idx <= favDim_; idx += idx & -idx) {
        favCntBit_[base + idx] += cnt;
        favDurBit_[base + idx] += dur;
    }
}

void ConferenceTallies::favPrefix(int capClass, int rank, int& cnt, std::int64_t& dur) const {
    const std::size_t base = static_cast<std::size_t>(capClass) * (favDim_ + 1);
    cnt = 0;
    dur = 0;
    for (int idx = rank; idx > 0; idx -= idx & -idx) {
        cnt += favCntBit_[base + idx];
        dur += favDurBit_[base + idx];
    }
}

void ConferenceTallies::applyAggregates(int talk, int slot, int room, int sign) {
    const std::size_t sAt = static_cast<std::size_t>(slot);
    const std::size_t cellAt = sAt * roomCount_ + room;
    slotCnt_[sAt] += sign;
    cellCnt_[cellAt] += sign;
    for (int t : themeD_[talk]) {
        themeCnt_[sAt * themeDim_ + t] += sign;
        themeCellCnt_[cellAt * themeDim_ + t] += sign;
        const std::size_t taBase = (sAt * themeDim_ + t) * audDim_;
        for (int a : audD_[talk]) themeAudCnt_[taBase + a] += sign;
    }
    for (int sec : sectorD_[talk]) sectorCnt_[sAt * sectorDim_ + sec] += sign;
    for (int a : audD_[talk]) audCnt_[sAt * audDim_ + a] += sign;
    const int lvl = lvlD_[talk];
    for (int c : contentD_[talk]) {
        contentCnt_[sAt * contentDim_ + c] += sign;
        contentLvlCnt_[(sAt * contentDim_ + c) * levelDim_ + lvl] += sign;
    }
    for (int m : mutexD_[talk]) mutexCnt_[sAt * mutexDim_ + m] += sign;
    levelCnt_[sAt * levelDim_ + lvl] += sign;
    langCnt_[sAt * langDim_ + langD_[talk]] += sign;

    const int cls = capCls_[room];
    const std::int64_t dur = schedule_->slotDur[slot];
    favAdd(cls, favRank_[talk], sign, sign * dur);
    capTotalCnt_[cls] += sign;
    capTotalDur_[cls] += sign * dur;
}

void ConferenceTallies::addPairUnits(int talk, int slot, int room, std::int64_t sign) {
    const ConferenceSchedule& s = *schedule_;
    Breakdown& b = breakdown_;
    const std::int64_t durI = s.slotDur[slot];

    // --- sparse: talks sharing a speaker (speakerConflictCost, pause) ---
    ++epoch_;
    for (int k : s.talkSpeakersSorted[talk]) {
        for (int j : spkTalks_[static_cast<std::size_t>(k)]) {
            if (j == talk || seen_[j] == epoch_) continue;
            seen_[j] = epoch_;
            if (assign_[j] < 0) continue;
            const int sj = s.timeslotIndexOf(assign_[j]);
            const std::int64_t overlap = ScoreCalculator::overlapMinutes(s, slot, sj);
            if (overlap > 0) {
                const int shared = ScoreCalculator::overlappingCount(s.talkSpeakersSorted[talk],
                                                                     s.talkSpeakersSorted[j]);
                b.speakerConflictCost += sign * shared * overlap;
            }
            if (!ScoreCalculator::pauseExists(s, slot, sj, s.minimumConsecutiveTalksPauseInMinutes))
                b.consecutiveTalksPauseCost += sign * (durI + s.slotDur[sj]);
        }
    }

    // --- sparse: prerequisite adjacency (both directions) -----------------
    for (int j : s.talkPrereqSorted[talk])  // j is a prerequisite of i
    {
        if (j == talk || j < 0 || j >= talkCount_ || assign_[j] < 0) continue;
        const int sj = s.timeslotIndexOf(assign_[j]);
        if (s.slotEnd[sj] > s.slotStart[slot])
            b.talkPrerequisiteTalksCost += sign * (durI + s.slotDur[sj]);
    }
    for (int j : prereqRev_[static_cast<std::size_t>(talk)]) {  // i is a prerequisite of j
        if (assign_[j] < 0) continue;
        const int sj = s.timeslotIndexOf(assign_[j]);
        if (s.slotEnd[slot] > s.slotStart[sj])
            b.talkPrerequisiteTalksCost += sign * (durI + s.slotDur[sj]);
    }

    // --- dense: one pass over the slots, reading the occupancy tables -----
    const std::int64_t dayI = s.slotDay[slot];
    const std::int64_t endI = s.slotEnd[slot];
    const std::int64_t startI = s.slotStart[slot];
    const int lvlI = lvlD_[talk];
    for (int sj = 0; sj < slotCount_; ++sj) {
        const int cnt = slotCnt_[sj];
        if (cnt == 0) continue;
        const std::size_t sAt = static_cast<std::size_t>(sj);
        const std::int64_t durJ = s.slotDur[sj];
        const std::int64_t combined = durI + durJ;
        const std::int64_t overlap = ScoreCalculator::overlapMinutes(s, slot, sj);

        std::int64_t themeSum = 0;
        for (int t : themeD_[talk]) themeSum += themeCnt_[sAt * themeDim_ + t];
        std::int64_t contentSum = 0;
        for (int c : contentD_[talk]) contentSum += contentCnt_[sAt * contentDim_ + c];

        if (overlap > 0) {
            // roomConflictCost.
            b.roomConflictCost += sign * overlap * cellCnt_[sAt * roomCount_ + room];
            // talkMutuallyExclusiveTalksTagsCost.
            std::int64_t mutexSum = 0;
            for (int m : mutexD_[talk]) mutexSum += mutexCnt_[sAt * mutexDim_ + m];
            b.talkMutuallyExclusiveTalksTagsCost += sign * mutexSum * overlap;
            // themeTrackConflictCost / sectorConflictCost /
            // contentConflictCost.
            b.themeTrackConflictCost += sign * themeSum * overlap;
            std::int64_t sectorSum = 0;
            for (int sec : sectorD_[talk]) sectorSum += sectorCnt_[sAt * sectorDim_ + sec];
            b.sectorConflictCost += sign * sectorSum * overlap;
            b.contentConflictCost += sign * contentSum * overlap;
            // audienceTypeThemeTrackConflictCost (theme x audience joint).
            std::int64_t taSum = 0;
            for (int t : themeD_[talk]) {
                const std::size_t taBase = (sAt * themeDim_ + t) * audDim_;
                for (int a : audD_[talk]) taSum += themeAudCnt_[taBase + a];
            }
            b.audienceTypeThemeTrackConflictCost += sign * taSum * overlap;
        }

        // Same-timeslot diversity rewards.
        if (sj == slot) {
            std::int64_t audSum = 0;
            for (int a : audD_[talk]) audSum += audCnt_[sAt * audDim_ + a];
            b.audienceTypeDiversityCost += sign * audSum * durI;
            b.audienceLevelDiversityCost += sign * (cnt - levelCnt_[sAt * levelDim_ + lvlI]) * durI;
            b.languageDiversityCost +=
                    sign * (cnt - langCnt_[sAt * langDim_ + langD_[talk]]) * durI;
        }

        if (dayI == s.slotDay[sj]) {
            // themeTrackRoomChangeCost (same day, OTHER rooms).
            std::int64_t sameRoomThemes = 0;
            const std::size_t cellAt = sAt * roomCount_ + room;
            for (int t : themeD_[talk]) sameRoomThemes += themeCellCnt_[cellAt * themeDim_ + t];
            b.themeTrackRoomChangeCost += sign * (themeSum - sameRoomThemes) * combined;
        } else {
            // differentDayTalksCost (shared content/theme on different days).
            b.differentDayTalksCost += sign * (contentSum + themeSum) * combined;
        }

        // contentAudienceLevelFlowViolationCost (both orders).
        if (!contentD_[talk].empty()) {
            if (endI > s.slotStart[sj]) {
                std::int64_t gt = 0;
                for (int c : contentD_[talk]) {
                    const std::size_t clBase = (sAt * contentDim_ + c) * levelDim_;
                    for (int l = lvlI + 1; l < levelDim_; ++l) gt += contentLvlCnt_[clBase + l];
                }
                b.contentAudienceLevelFlowViolationCost += sign * gt * combined;
            }
            if (s.slotEnd[sj] > startI) {
                std::int64_t lt = 0;
                for (int c : contentD_[talk]) {
                    const std::size_t clBase = (sAt * contentDim_ + c) * levelDim_;
                    for (int l = 0; l < lvlI; ++l) lt += contentLvlCnt_[clBase + l];
                }
                b.contentAudienceLevelFlowViolationCost += sign * lt * combined;
            }
        }
    }

    // --- dense: popularTalksRoomSizeCost (per-capacity-class Fenwick trees)
    const int capI = s.rooms[room].capacity;
    const int rankI = favRank_[talk];
    for (int cls = 0; cls < capDim_; ++cls) {
        if (capTotalCnt_[cls] == 0) continue;
        if (capVal_[cls] < capI) {
            // j in a smaller room with MORE favorites.
            int cntLe;
            std::int64_t durLe;
            favPrefix(cls, rankI, cntLe, durLe);
            const int cntGt = capTotalCnt_[cls] - cntLe;
            const std::int64_t durGt = capTotalDur_[cls] - durLe;
            b.popularTalksRoomSizeCost += sign * (cntGt * durI + durGt);
        } else if (capVal_[cls] > capI) {
            // j in a bigger room with FEWER favorites.
            int cntLt;
            std::int64_t durLt;
            favPrefix(cls, rankI - 1, cntLt, durLt);
            b.popularTalksRoomSizeCost += sign * (cntLt * durI + durLt);
        }
    }
}

bool ConferenceTallies::isHotTalk(int talk) const {
    const int slotRoom = assign_[talk];
    if (slotRoom < 0) return false;
    const ConferenceSchedule& s = *schedule_;
    const int slot = s.timeslotIndexOf(slotRoom);
    const int room = s.roomIndexOf(slotRoom);
    const std::size_t slotAt = static_cast<std::size_t>(talk) * slotCount_ + slot;
    const std::size_t roomAt = static_cast<std::size_t>(talk) * roomCount_ + room;
    if (!slotCompat_[slotAt] || !roomCompat_[roomAt]) return true;  // talkTypeIncompatibilityCost
    if (slotTags_[slotAt].anyHard() || roomTags_[roomAt].anyHard())
        return true;                              // required/prohibited timeslot/room tags
    if (unavailSpkCnt_[slotAt] > 0) return true;  // speakerUnavailabilityCost
    if (ScoreCalculator::roomUnavailableAt(s, room, slot)) return true;  // roomUnavailabilityCost
    if (cellCnt_[static_cast<std::size_t>(slot) * roomCount_ + room] >= 2)
        return true;  // same-cell roomConflictCost
    return false;
}

void ConferenceTallies::insert(int talk, int slotRoom) {
    if (assign_[talk] >= 0) retract(talk);
    const ConferenceSchedule& s = *schedule_;
    const int slot = s.timeslotIndexOf(slotRoom);
    const int room = s.roomIndexOf(slotRoom);
    addUnaryUnits(talk, slot, room, +1);
    addPairUnits(talk, slot, room, +1);
    applyAggregates(talk, slot, room, +1);
    if (s.talks[talk].crowdControlRisk > 0) {
        const int old = crowdCnt_[slot]++;
        applyCrowdDelta(slot, old + 1, old);
    }
    applySpeakerDays(talk, slot, +1);
    assign_[talk] = slotRoom;
}

void ConferenceTallies::retract(int talk) {
    const int slotRoom = assign_[talk];
    if (slotRoom < 0) return;
    assign_[talk] = -1;
    const ConferenceSchedule& s = *schedule_;
    const int slot = s.timeslotIndexOf(slotRoom);
    const int room = s.roomIndexOf(slotRoom);
    addUnaryUnits(talk, slot, room, -1);
    applyAggregates(talk, slot, room, -1);
    addPairUnits(talk, slot, room, -1);
    if (s.talks[talk].crowdControlRisk > 0) {
        const int old = crowdCnt_[slot]--;
        applyCrowdDelta(slot, old - 1, old);
    }
    applySpeakerDays(talk, slot, -1);
}

}  // namespace cs
