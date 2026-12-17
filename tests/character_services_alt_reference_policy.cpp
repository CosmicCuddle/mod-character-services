// Standalone policy tests; not compiled or run until owner approval.
#include "../src/CharacterServicesAltReferencePolicy.h"
#include <cassert>

using namespace CharacterServicesAltReference;

int main()
{
    auto defaultPref=DecodePreference(1,std::nullopt,std::nullopt,std::nullopt);
    assert(defaultPref && defaultPref->mode==Mode::Automatic && defaultPref->revision==0);
    auto manualPref=DecodePreference(1,1,2,5);
    assert(manualPref && manualPref->guid==2 && manualPref->revision==5);
    auto unlinkedPref=DecodePreference(1,2,std::nullopt,6);
    assert(unlinkedPref && unlinkedPref->mode==Mode::Unlinked);
    assert(!DecodePreference(1,1,1,5));
    assert(!DecodePreference(1,1,std::nullopt,5));
    assert(!DecodePreference(1,0,2,5));
    assert(!DecodePreference(1,2,0,5));
    assert(!DecodePreference(1,3,std::nullopt,5));
    assert(!DecodePreference(1,0,std::nullopt,0));
    assert(!DecodePreference(1,std::nullopt,std::nullopt,5));
    Buyer buyer{1, 42, 0, 0, 0};
    std::vector<Candidate> candidates{
        {1,42,18,18,true,true}, // self
        {2,42,7,7,true,true},
        {3,42,5,5,true,true},
        {4,99,18,18,true,true}, // different account
        {5,42,18,18,false,true}, // unverified/non-human
        {6,42,18,18,true,false}, // deleted/inactive
        {7,42,2,7,true,true}, // purchased stage cannot raise verified ceiling
        {8,42,7,6,true,true}, // effective cap
        {9,42,7,7,true,true}, // tie
        {10,42,18,18,true,true}, {10,42,0,0,false,false}, // duplicate
        {11,42,19,19,true,true} // invalid stage
    };
    auto offers = Alternatives(buyer, candidates);
    assert(offers.size() == 5);
    assert(Resolve(Mode::Automatic, 0, offers)->guid == 2);
    assert(Resolve(Mode::Manual, 3, offers)->target == 5);
    assert(Resolve(Mode::Manual, 7, offers)->target == 2);
    assert(Resolve(Mode::Manual, 8, offers)->target == 6);
    assert(!Resolve(Mode::Manual, 4, offers));
    assert(!Resolve(Mode::Manual, 10, offers));
    assert(!Resolve(Mode::Unlinked, 2, offers));
    std::reverse(candidates.begin(), candidates.end());
    assert(Resolve(Mode::Automatic, 0, Alternatives(buyer, candidates))->guid == 2);
    buyer.serviceCap = 5;
    buyer.realmCap = 4;
    assert(Resolve(Mode::Automatic, 0, Alternatives(buyer, candidates))->target == 4);
    buyer.rawStage = 4;
    assert(Resolve(Mode::Manual, 3, Alternatives(buyer, candidates))->guid == 3);
    assert(!HasCatchUp(buyer, *Resolve(Mode::Manual, 3, Alternatives(buyer, candidates))));
    buyer.rawStage = 6;
    buyer.serviceCap = buyer.realmCap = 0;
    candidates.push_back({12,42,13,12,true,true});
    assert(Resolve(Mode::Automatic, 0, Alternatives(buyer, candidates))->guid == 12);
    assert(Resolve(Mode::Automatic, 0, Alternatives(buyer, candidates))->target == 7);
    buyer.rawStage = 7;
    auto linked = Resolve(Mode::Automatic, 0, Alternatives(buyer, candidates));
    assert(linked && linked->guid == 12);
    assert(!HasCatchUp(buyer, *linked));
    assert(Resolve(Mode::Manual, 3, Alternatives(buyer, candidates))->guid == 3);
    buyer.rawStage = 0;
    assert(HasCatchUp(buyer, *Resolve(Mode::Manual, 3, Alternatives(buyer, candidates))));
    buyer.rawStage = 18;
    assert(Resolve(Mode::Automatic, 0, Alternatives(buyer, candidates))->guid == 12);
}
