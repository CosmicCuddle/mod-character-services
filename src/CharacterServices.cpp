/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ScriptMgr.h"
#include "Player.h"
#include "Config.h"
#include "Chat.h"
#include "ScriptedGossip.h"
#include "IndividualProgression.h"
#include "CharacterServicesAltReferencePolicy.h"
#include "DatabaseEnv.h"
#include "Field.h"
#include "QueryResult.h"
#include "WorldSession.h"

class CharacterServices : public CreatureScript
{
  public:
    CharacterServices() : CreatureScript("character_services") { }

    static bool ProtectedPurchaseTestEnabled()
    {
#if defined(COSMIC_IP_PROTECTED_CONFIRMED_QUEUE_API_VERSION) && defined(COSMIC_PROTECTED_SUCCESSOR_LOGIN_API_VERSION)
      return WorldSession::ProtectedWriteOwnershipEnabled() &&
        sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalVezrathPurchases",false) &&
        sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalControlledRelogPayments",false) &&
        sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalLoginSnapshot",false);
#else
      return false;
#endif
    }

    bool OnGossipHello(Player* player, Creature* creature) override
    {
      if (!sConfigMgr->GetOption<bool>("CharacterServices.Enable", false))
       return false;

      if (!player || !player->GetSession())
          return false;

#if defined(COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION)
      player->GetSession()->ClearControlledRelogOffer();
#endif
      if (HasPendingControlledPurchase(player))
      {
        ChatHandler(player->GetSession()).PSendSysMessage("A progression service is being processed. Please finish that service before choosing another.");
        CloseGossipMenuFor(player);
        return false;
      }
      if (HasPendingIdentityService(player))
      {
        ChatHandler(player->GetSession()).PSendSysMessage("You already have a pending service. Please log out to use it.");
        CloseGossipMenuFor(player);
        return false;
      }

      if (sConfigMgr->GetOption<bool>("CharacterServices.NameChange.Enable", false))
        AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, "|TInterface/Icons/inv_misc_note_02:50:50|tChange My Name", GOSSIP_SENDER_MAIN, 1, "Confirm Name Change.", GetServiceCost(player, 1), false);
      if (sConfigMgr->GetOption<bool>("CharacterServices.AppearanceChange.Enable", false))
        AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, "|TInterface/Icons/ability_rogue_disguise:50:50|tChange My Appearance", GOSSIP_SENDER_MAIN, 2, "Confirm Appearance Change.", GetServiceCost(player, 2), false);
      if (sConfigMgr->GetOption<bool>("CharacterServices.RaceChange.Enable", false))
        AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, "|TInterface/Icons/inv_misc_grouplooking:50:50|tChange My Race", GOSSIP_SENDER_MAIN, 3, "Confirm Race Change.", GetServiceCost(player, 3), false);
      if (sConfigMgr->GetOption<bool>("CharacterServices.FactionChange.Enable", false))
        AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, "|TInterface/Icons/inv_bannerpvp_03:50:50|tChange My Faction", GOSSIP_SENDER_MAIN, 4, "Confirm Faction Change.", GetServiceCost(player, 4), false);
      
      // The new progression mode must never expose the old tier debit.
      // Paid progression remains unavailable until the verified purchase
      // caller exists. Free preference changes require separate admission proof.
      if (UsesManagedProgressionMenu(player))
      {
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Review my progression", GOSSIP_SENDER_MAIN, ManagedProgressionStatusAction);
#if defined(COSMIC_IP_CONTROLLED_EXPANSION_OFFER_API_VERSION) && COSMIC_IP_CONTROLLED_EXPANSION_OFFER_API_VERSION >= 1
        // Read-only development offer review. Do not use a gossip money
        // field or advertise a purchase until the writer gate is proven.
        if (creature && creature->GetEntry()==390011 && CanChooseReference(player) &&
            sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalLoginSnapshot",false))
        {
#if defined(COSMIC_IP_CONTROLLED_REFERENCE_OFFER_API_VERSION) && defined(COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION)
          // Present only currently verified offers. The preview is not
          // authority: selection and confirmation still re-read the exact
          // character, reference and price. A bundle is possible only
          // when two or more tiers remain (the tariff policy owns this).
          if (auto travel=ReadReferenceOffer(player,PurchaseService::Travel))
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,
              "Review Early Flight Paths ("+FormatOfferCopper(travel->tariff.total)+")",
              GOSSIP_SENDER_MAIN,TravelOfferReviewAction);
          if (auto next=ReadReferenceOffer(player,PurchaseService::NextTier))
          {
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,
              "Review Purchase Next Tier ("+FormatOfferCopper(next->tariff.total)+")",
              GOSSIP_SENDER_MAIN,NextOfferReviewAction);
            namespace T=IndividualProgressionAltTariff;
            auto bundle=T::MakeQuote(next->tariff.start,next->ceiling,T::Kind::Complete);
            if (bundle && next->before.money>=bundle->total)
            {
              // Verify every remaining marker, not just the next one.
              auto complete=ReadReferenceOffer(player,PurchaseService::Complete);
              if (complete)
                AddGossipItemFor(player,GOSSIP_ICON_CHAT,
                  "Review Complete Catch-Up ("+FormatOfferCopper(complete->tariff.total)+")",
                  GOSSIP_SENDER_MAIN,BundleOfferReviewAction);
            }
          }
#endif
          namespace E=IndividualProgressionExpansionPolicy;
          if (sIndividualProgression->CanPurchaseExpansion(player,static_cast<uint8>(E::Era::Tbc),25000000)==E::PurchaseResult::Success)
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,"Review The Burning Crusade passage (2,500 gold)",GOSSIP_SENDER_MAIN,TbcOfferReviewAction);
          if (sIndividualProgression->CanPurchaseExpansion(player,static_cast<uint8>(E::Era::Wrath),75000000)==E::PurchaseResult::Success)
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,"Review Wrath of the Lich King passage (7,500 gold)",GOSSIP_SENDER_MAIN,WrathOfferReviewAction);
        }
#endif
#if defined(COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION) && COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 2
        // Only confirmed free preference changes may use the narrow reference
        // transaction; paid progression and travel remain unavailable.
        if (CanPreviewReferenceChange(player))
        {
#if COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 3
          if (creature && creature->GetEntry()==390011 && CanChooseReference(player))
          {
#if COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 6
            // Materialize the implicit default only if no preference row
            // exists. Explicit manual and unlink choices remain untouched.
            if (!player->GetSession()->CanRequestManagedReferenceChoice())
              player->GetSession()->QueueDefaultReferenceInitialization(&CharacterServices::CanChooseReference);
#endif
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,"Automatically choose my reference character",GOSSIP_SENDER_MAIN,ReferenceAutomaticChoiceAction,
              "Use automatic reference selection? This is free and does not change your progression.",0,false);
#if COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 5 && defined(COSMIC_IP_AUDITED_REFERENCE_API_VERSION)
            if (!player->GetSession()->CanRequestManagedReferenceChoice())
              AddGossipItemFor(player,GOSSIP_ICON_CHAT,"Choose another reference character",GOSSIP_SENDER_MAIN,ReferenceManualMenuAction);
#endif
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,"Unlink my reference character",GOSSIP_SENDER_MAIN,ReferenceUnlinkChoiceAction,
              "Unlink your reference? This is free and does not remove previously purchased progression or travel.",0,false);
          }
          else
#endif
          {
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,"Review automatic reference selection (preview)",GOSSIP_SENDER_MAIN,ReferenceAutomaticPreviewAction);
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,"Review unlinking my reference (preview)",GOSSIP_SENDER_MAIN,ReferenceUnlinkPreviewAction);
          }
        }
#endif
      }
      // Preserve the established tier menu when the new features are off.
      else if (sConfigMgr->GetOption<bool>("CharacterServices.ProgressionTier.Enable", false))
      {
        uint8 currentTier = sIndividualProgression->GetPlayerProgressionFromQuests(player);
        uint8 maxAllowedTier = sConfigMgr->GetOption<uint8>("CharacterServices.ProgressionTier.MaxApplicableTier", 0);
        bool requireAccountUnlock = sConfigMgr->GetOption<bool>("CharacterServices.ProgressionTier.RequireAccountUnlock", true);

        // When RequireAccountUnlock is true (default), the ceiling is the account's
        // highest achieved tier. When false, any character may buy up to the top tier
        // without another character having unlocked it first.
        uint8 accountMaxTier = requireAccountUnlock
          ? sIndividualProgression->GetAccountProgression(player->GetSession()->GetAccountId())
          : PROGRESSION_WOTLK_TIER_5;

        // If MaxApplicableTier is set (non-zero), use it as a cap on the account's max tier
        if (maxAllowedTier > 0 && accountMaxTier > maxAllowedTier)
          accountMaxTier = maxAllowedTier;

        uint8 nextTier = GetNextProgressionTier(currentTier);

        // Only offer if the account has unlocked the next tier and the player is not at max progression
        if (currentTier < PROGRESSION_WOTLK_TIER_5 && nextTier <= accountMaxTier)
        {
          std::string nextTierName = GetProgressionTierName(nextTier);
          std::string tierIcon = GetTierIcon(nextTier);

          AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1,
            "|T" + tierIcon + ":50:50|tProgress to " + nextTierName,
            GOSSIP_SENDER_MAIN, 100 + nextTier, // Use 100 + tier as the action ID
            "Purchase progression to: " + nextTierName,
            GetProgressionTierCost(nextTier), false);
        }
        else if (currentTier < PROGRESSION_WOTLK_TIER_5) // Not at max, but nothing unlocked to buy yet
        {
          ChatHandler(player->GetSession()).PSendSysMessage("Your account has not unlocked a higher progression tier yet. Progress further on another character to unlock it here.");
        }
      }

      SendGossipMenuFor(player, DEFAULT_GOSSIP_MESSAGE, creature->GetGUID());

      return true;
    }

    bool OnGossipSelect(Player* player, Creature* creature, uint32 sender, uint32 action) override
    {
      if (!player || !player->GetSession())
          return false;
          
      ClearGossipMenuFor(player);
      // A stale menu must not collect another service payment while a
      // confirmed controlled relog or an identity service is pending.
      if (HasPendingControlledPurchase(player) || HasPendingIdentityService(player))
      {
#if defined(COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION)
        player->GetSession()->ClearControlledRelogOffer();
#endif
        ChatHandler(player->GetSession()).PSendSysMessage("You already have a pending service. Please finish it before choosing another.");
        CloseGossipMenuFor(player);
        return false;
      }
#if defined(COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION)
      if (action!=TbcOfferConfirmAction && action!=WrathOfferConfirmAction &&
          action!=TravelOfferConfirmAction && action!=NextOfferConfirmAction && action!=BundleOfferConfirmAction)
        player->GetSession()->ClearControlledRelogOffer();
#endif

      // Never allow a stale/forged legacy tier selection to bypass the
      // replacement menu. The status action cannot debit or grant anything.
      if (action == ManagedProgressionStatusAction)
      {
        if (sender != GOSSIP_SENDER_MAIN || !sConfigMgr->GetOption<bool>("CharacterServices.Enable", false) ||
            !UsesManagedProgressionMenu(player))
        {
          CloseGossipMenuFor(player);
          return false;
        }
        ShowManagedProgressionStatus(player);
        CloseGossipMenuFor(player);
        return true;
      }

#if defined(COSMIC_IP_CONTROLLED_EXPANSION_OFFER_API_VERSION) && COSMIC_IP_CONTROLLED_EXPANSION_OFFER_API_VERSION >= 1
      if (action==TbcOfferReviewAction || action==WrathOfferReviewAction)
      {
        if (sender!=GOSSIP_SENDER_MAIN || !creature || creature->GetEntry()!=390011 ||
            !CanChooseReference(player) ||
            !sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalLoginSnapshot",false))
        {
          CloseGossipMenuFor(player);
          return false;
        }
        namespace E=IndividualProgressionExpansionPolicy;
        auto offer=sIndividualProgression->ReadControlledExpansionOffer(player,
            static_cast<uint8>(action==TbcOfferReviewAction?E::Era::Tbc:E::Era::Wrath));
        ChatHandler chat(player->GetSession());
        if (!offer)
          chat.PSendSysMessage("The passage offer could not be verified against your saved character. No gold was charged.");
        else
        {
#if defined(COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION) && COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION >= 1
          // The token is bound to this NPC, attachment and exact immutable
          // offer. No client-supplied price and no automatic debit.
          bool const paidConfirmation=ProtectedPurchaseTestEnabled();
          auto token=player->GetSession()->StageControlledRelogOffer(creature->GetGUID(),offer->era,
            [shown=*offer,paidConfirmation](Player* current)
            {
              if (!CanChooseReference(current)) return;
#if defined(COSMIC_IP_PROTECTED_CONFIRMED_QUEUE_API_VERSION) && defined(COSMIC_PROTECTED_SUCCESSOR_LOGIN_API_VERSION)
              if (paidConfirmation)
              {
                bool queued=ProtectedPurchaseTestEnabled() &&
                    sIndividualProgression->QueueConfirmedProtectedPurchase(current,shown);
                current->SendSystemMessage(queued?
                    "Purchase queued for controlled logout. Payment has not yet been confirmed.":
                    "Purchase could not be queued. No gold was charged.");
                return;
              }
#endif
#if defined(COSMIC_IP_CONFIRMED_RELOG_PLAN_API_VERSION)
              if (sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalControlledRelogPayments",false))
              {
                auto plan=sIndividualProgression->PrepareConfirmedRelogPurchase(current,shown);
                // Real quote/preimage prepared in the owner callback. Until
                // DEV-02's verified writer boundary is available, do not
                // submit, queue a relog, or advertise a successful purchase.
                current->SendSystemMessage(plan?
                  "Purchase plan verified; protected payment execution is unavailable. No gold was charged.":
                  "Purchase plan could not be verified. No gold was charged.");
                return;
              }
#endif
              auto fresh=sIndividualProgression->ReadControlledExpansionOffer(current,shown.era);
              if (!fresh || fresh->era!=shown.era || fresh->copper!=shown.copper ||
                  !IndividualProgressionAltPurchase::SameSnapshot(shown.before,fresh->before))
              {
                current->SendSystemMessage("Passage offer changed. No gold was charged.");
                return;
              }
              // Do not invent durable quote revisions or writer proof.
              current->SendSystemMessage("Passage confirmation verified. Purchase execution is not available yet. No gold was charged.");
            });
          if (token)
          {
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,
              std::string(paidConfirmation?"Confirm passage purchase (":"Confirm passage review (")+
                  std::to_string(offer->copper/10000)+" gold)",
              token,action==TbcOfferReviewAction?TbcOfferConfirmAction:WrathOfferConfirmAction,
              paidConfirmation?"Confirm this exact purchase? You will be logged out. Gold is charged only if the protected purchase succeeds.":
                  "Confirm this exact offer for review only? No gold will be deducted.",0,false);
            SendGossipMenuFor(player,DEFAULT_GOSSIP_MESSAGE,creature->GetGUID());
            return true;
          }
#endif
          chat.PSendSysMessage("Passage confirmation is unavailable. No gold was charged.");
        }
        CloseGossipMenuFor(player);
        return true;
      }
#if defined(COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION) && COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION >= 1
      if (action==TbcOfferConfirmAction || action==WrathOfferConfirmAction)
      {
        namespace E=IndividualProgressionExpansionPolicy;
        bool queued=creature && creature->GetEntry()==390011 && CanChooseReference(player) &&
            player->GetSession()->ConfirmControlledRelogOffer(creature->GetGUID(),
                static_cast<uint8>(action==TbcOfferConfirmAction?E::Era::Tbc:E::Era::Wrath),sender);
        if (!queued)
        {
          player->GetSession()->ClearControlledRelogOffer();
          ChatHandler(player->GetSession()).PSendSysMessage("Passage offer expired or changed. No gold was charged.");
        }
        CloseGossipMenuFor(player);
        return true;
      }
#endif
#endif

#if defined(COSMIC_IP_CONTROLLED_REFERENCE_OFFER_API_VERSION) && COSMIC_IP_CONTROLLED_REFERENCE_OFFER_API_VERSION >= 1 && defined(COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION)
      if (action==TravelOfferReviewAction || action==NextOfferReviewAction || action==BundleOfferReviewAction)
      {
        if (sender!=GOSSIP_SENDER_MAIN || !creature || creature->GetEntry()!=390011 ||
            !CanChooseReference(player) ||
            !sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalLoginSnapshot",false))
        {
          CloseGossipMenuFor(player);
          return false;
        }
        namespace P=IndividualProgressionAltPurchase;
        auto service=action==TravelOfferReviewAction?P::Service::Travel:
            action==NextOfferReviewAction?P::Service::NextTier:P::Service::Complete;
        auto shown=ReadReferenceOffer(player,service);
        if (!shown)
        {
          ChatHandler(player->GetSession()).PSendSysMessage("This service is not currently available for your verified reference, character state or gold balance. No gold was charged.");
          CloseGossipMenuFor(player);
          return true;
        }
        // Separate service token namespace from the existing expansion era
        // values. The server retains the entire immutable offer.
        bool const paidConfirmation=ProtectedPurchaseTestEnabled();
        auto token=player->GetSession()->StageControlledRelogOffer(creature->GetGUID(),
            ReferenceOfferToken(service),[offer=*shown,paidConfirmation](Player* current)
            {
#if defined(COSMIC_IP_PROTECTED_CONFIRMED_QUEUE_API_VERSION) && defined(COSMIC_PROTECTED_SUCCESSOR_LOGIN_API_VERSION)
              if (paidConfirmation)
              {
                bool queued=CanChooseReference(current) && ProtectedPurchaseTestEnabled() &&
                    sIndividualProgression->QueueConfirmedProtectedPurchase(current,offer);
                current->SendSystemMessage(queued?
                    "Purchase queued for controlled logout. Payment has not yet been confirmed.":
                    "Purchase could not be queued. No gold was charged.");
                return;
              }
#endif
#if defined(COSMIC_IP_CONFIRMED_RELOG_PLAN_API_VERSION)
              if (CanChooseReference(current) &&
                  sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalControlledRelogPayments",false))
              {
                auto plan=sIndividualProgression->PrepareConfirmedRelogPurchase(current,offer);
                current->SendSystemMessage(plan?
                  "Purchase plan verified; protected payment execution is unavailable. No gold was charged.":
                  "Purchase plan could not be verified. No gold was charged.");
                return;
              }
#endif
              auto fresh=CanChooseReference(current)?ReadReferenceOffer(current,offer.service):std::nullopt;
              if (!fresh || !SameReferenceOffer(offer,*fresh))
              {
                current->SendSystemMessage("The offer changed or expired. No gold was charged.");
                return;
              }
              current->SendSystemMessage("Offer verified. Purchase execution is not available yet. No gold was charged.");
            });
        if (!token)
        {
          CloseGossipMenuFor(player);
          return false;
        }
        auto confirmAction=service==P::Service::Travel?TravelOfferConfirmAction:
            service==P::Service::NextTier?NextOfferConfirmAction:BundleOfferConfirmAction;
        std::string description=service==P::Service::Travel?
          "Early Flight Paths: visibility only; normal faction, discovery and fares apply.":
          "Current: "+GetProgressionTierName(shown->tariff.start)+"; target: "+
          GetProgressionTierName(shown->tariff.target)+".";
        if (service==P::Service::Complete)
          description+=" Subtotal: "+FormatOfferCopper(shown->tariff.subtotal)+
            "; convenience surcharge (15%): "+FormatOfferCopper(shown->tariff.surcharge)+".";
        description+=" Total: "+FormatOfferCopper(shown->tariff.total)+
          "; available: "+FormatOfferCopper(shown->before.money)+
          (paidConfirmation?". Confirm purchase? You will be logged out. Gold is charged only if the protected purchase succeeds.":
            ". Confirm review only? No gold will be deducted.");
        AddGossipItemFor(player,GOSSIP_ICON_CHAT,std::string(paidConfirmation?"Confirm purchase (":"Confirm review (")+FormatOfferCopper(shown->tariff.total)+")",
          token,confirmAction,description,0,false);
        AddGossipItemFor(player,GOSSIP_ICON_CHAT,"Back",GOSSIP_SENDER_MAIN,ReferenceOfferBackAction);
        SendGossipMenuFor(player,DEFAULT_GOSSIP_MESSAGE,creature->GetGUID());
        return true;
      }
      if (action==TravelOfferConfirmAction || action==NextOfferConfirmAction || action==BundleOfferConfirmAction)
      {
        namespace P=IndividualProgressionAltPurchase;
        auto service=action==TravelOfferConfirmAction?P::Service::Travel:
          action==NextOfferConfirmAction?P::Service::NextTier:P::Service::Complete;
        bool queued=creature && creature->GetEntry()==390011 && CanChooseReference(player) &&
          player->GetSession()->ConfirmControlledRelogOffer(creature->GetGUID(),ReferenceOfferToken(service),sender);
        if (!queued)
        {
          player->GetSession()->ClearControlledRelogOffer();
          ChatHandler(player->GetSession()).PSendSysMessage("Offer expired or changed. No gold was charged.");
        }
        CloseGossipMenuFor(player);
        return true;
      }
      if (action==ReferenceOfferBackAction)
      {
        if (sender!=GOSSIP_SENDER_MAIN || !creature || creature->GetEntry()!=390011 || !CanChooseReference(player))
        {
          CloseGossipMenuFor(player);
          return false;
        }
        return OnGossipHello(player,creature);
      }
#endif

      if (action==ReferenceAutomaticPreviewAction || action==ReferenceUnlinkPreviewAction)
      {
        bool queued=false;
#if defined(COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION) && COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 2
        if (sender==GOSSIP_SENDER_MAIN && CanPreviewReferenceChange(player))
          queued=player->GetSession()->QueueManagedReferencePreview(action==ReferenceAutomaticPreviewAction?0:2);
#endif
        if (!queued)
          ChatHandler(player->GetSession()).PSendSysMessage("Reference preview unavailable. No change was saved.");
        CloseGossipMenuFor(player);
        return queued;
      }

      if (action==ReferenceAutomaticChoiceAction || action==ReferenceUnlinkChoiceAction)
      {
        bool queued=false;
#if defined(COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION) && COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 3
        if (sender==GOSSIP_SENDER_MAIN && creature && creature->GetEntry()==390011 && CanChooseReference(player))
        {
          auto* session=player->GetSession();
          uint8 mode=action==ReferenceAutomaticChoiceAction?0:2;
#if COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 4
          if (!session->CanRequestManagedReferenceChoice())
            queued=session->QueueExclusiveReferenceChoice(mode,&CharacterServices::CanChooseReference);
          else
#endif
            queued=session->QueueManagedReferenceChoice(mode,&CharacterServices::CanChooseReference);
        }
#endif
        if (!queued)
          ChatHandler(player->GetSession()).PSendSysMessage("Reference change unavailable. No gold was charged.");
        CloseGossipMenuFor(player);
        return queued;
      }

#if defined(COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION) && COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 5 && defined(COSMIC_IP_AUDITED_REFERENCE_API_VERSION)
      if (action==ReferenceManualMenuAction || action==ReferenceManualChoiceAction)
      {
        if (!creature || creature->GetEntry()!=390011 || !CanChooseReference(player) ||
            player->GetSession()->CanRequestManagedReferenceChoice())
        {
          CloseGossipMenuFor(player);
          return false;
        }
        auto reports=sIndividualProgression->ReadAuditedReferenceReports(player);
        if (!reports)
        {
          ChatHandler(player->GetSession()).PSendSysMessage("Verified reference eligibility is unavailable. No change was saved.");
          CloseGossipMenuFor(player);
          return false;
        }
        if (action==ReferenceManualMenuAction)
        {
          if (sender!=GOSSIP_SENDER_MAIN)
          {
            CloseGossipMenuFor(player);
            return false;
          }
          if (reports->empty())
          {
            ChatHandler(player->GetSession()).PSendSysMessage("No independently authorized reference characters are currently available.");
            CloseGossipMenuFor(player);
            return true;
          }
          // This is a free identity choice, not a paid tier quote. The
          // server-owned gossip sender is the candidate GUID, not a price.
          for (auto const& report:*reports)
            AddGossipItemFor(player,GOSSIP_ICON_CHAT,report.name+" — "+GetProgressionTierName(report.eligibleStage),
              report.guid,ReferenceManualChoiceAction,
              "Choose "+report.name+" as your reference? No gold or progression changes.",0,false);
          SendGossipMenuFor(player,DEFAULT_GOSSIP_MESSAGE,creature->GetGUID());
          return true;
        }
        // Re-resolve this same character; never reinterpret a stale list
        // index as another identity or substitute the automatic reference.
        auto chosen=std::find_if(reports->begin(),reports->end(),[sender](auto const& report){return report.guid==sender;});
        bool queued=chosen!=reports->end() &&
            player->GetSession()->QueueExclusiveReferenceChoice(1,&CharacterServices::CanChooseReference,
                chosen->guid,chosen->authorizationRevision);
        if (!queued)
          ChatHandler(player->GetSession()).PSendSysMessage("Reference choice unavailable or stale. No gold was charged.");
        CloseGossipMenuFor(player);
        return queued;
      }
#endif

      // Handle progression tier purchases (action IDs 100+)
      if (action >= 100)
      {
        if (UsesManagedProgressionMenu(player) || !sConfigMgr->GetOption<bool>("CharacterServices.ProgressionTier.Enable", false))
        {
          CloseGossipMenuFor(player);
          return false;
        }

        // Validate the full-width action before narrowing to uint8. Future
        // service actions and malformed values must not wrap into a legal tier.
        if (action > 100u + static_cast<uint32>(PROGRESSION_WOTLK_TIER_5))
        {
          CloseGossipMenuFor(player);
          return false;
        }

        uint8 tierToPurchase = static_cast<uint8>(action - 100);

        // Validate the purchase before taking any money so a failed service never costs gold
        if (!CanPurchaseProgressionTier(player, tierToPurchase))
        {
          CloseGossipMenuFor(player);
          return false;
        }

        uint32 cost = GetProgressionTierCost(tierToPurchase);
        if (!player->HasEnoughMoney(cost))
        {
          ChatHandler(player->GetSession()).PSendSysMessage("You do not have enough money for this service.");
          CloseGossipMenuFor(player);
          return false;
        }

        player->ModifyMoney(-cost);
        ApplyProgressionTierPurchase(player, tierToPurchase);
        CloseGossipMenuFor(player);
        return true;
      }

      // Handle standard services (action IDs 1-4). Re-check the service is enabled
      // (and the action is valid) so a crafted gossip select cannot bypass the menu.
      if (!IsStandardServiceEnabled(action))
      {
        CloseGossipMenuFor(player);
        return false;
      }

      uint32 cost = GetServiceCost(player, action);
      if (!player->HasEnoughMoney(cost))
      {
        ChatHandler(player->GetSession()).PSendSysMessage("You do not have enough money for this service.");
        CloseGossipMenuFor(player);
        return false;
      }

      player->ModifyMoney(-cost);

      switch (action)
      {
          case 1:
            player->SetAtLoginFlag(AT_LOGIN_RENAME);
            ChatHandler(player->GetSession()).PSendSysMessage("{} flagged for name change at the character screen. Please log out.", player->GetPlayerName());
            break;
          case 2:
            player->SetAtLoginFlag(AT_LOGIN_CUSTOMIZE);
            ChatHandler(player->GetSession()).PSendSysMessage("{} flagged for appearance change at the character screen. Please log out.", player->GetPlayerName());
            break;
          case 3:
            player->SetAtLoginFlag(AT_LOGIN_CHANGE_RACE);
            ChatHandler(player->GetSession()).PSendSysMessage("{} flagged for race change at the character screen. Please log out.", player->GetPlayerName());
            break;
          case 4:
            player->SetAtLoginFlag(AT_LOGIN_CHANGE_FACTION);
            ChatHandler(player->GetSession()).PSendSysMessage("{} flagged for faction change at the character screen. Please log out.", player->GetPlayerName());
            break;
      }
      CloseGossipMenuFor(player);

      return true;
    }

    // Disjoint from identity services (1-4) and legacy progression (100+).
    static constexpr uint32 ManagedProgressionStatusAction = 50;
    static constexpr uint32 ReferenceAutomaticPreviewAction = 51;
    static constexpr uint32 ReferenceUnlinkPreviewAction = 52;
    static constexpr uint32 ReferenceAutomaticChoiceAction = 53;
    static constexpr uint32 ReferenceUnlinkChoiceAction = 54;
    static constexpr uint32 ReferenceManualMenuAction = 55;
    static constexpr uint32 ReferenceManualChoiceAction = 56;
    static constexpr uint32 TbcOfferReviewAction = 57;
    static constexpr uint32 WrathOfferReviewAction = 58;
    static constexpr uint32 TbcOfferConfirmAction = 59;
    static constexpr uint32 WrathOfferConfirmAction = 60;
    static constexpr uint32 TravelOfferReviewAction = 61;
    static constexpr uint32 NextOfferReviewAction = 62;
    static constexpr uint32 BundleOfferReviewAction = 63;
    static constexpr uint32 TravelOfferConfirmAction = 64;
    static constexpr uint32 NextOfferConfirmAction = 65;
    static constexpr uint32 BundleOfferConfirmAction = 66;
    static constexpr uint32 ReferenceOfferBackAction = 67;

#if defined(COSMIC_IP_CONTROLLED_REFERENCE_OFFER_API_VERSION) && COSMIC_IP_CONTROLLED_REFERENCE_OFFER_API_VERSION >= 1 && defined(COSMIC_CONTROLLED_RELOG_OFFER_API_VERSION)
    using ReferenceOffer=IndividualProgression::ControlledReferenceOffer;
    using PurchaseService=IndividualProgressionAltPurchase::Service;
    static uint8 ReferenceOfferToken(PurchaseService service)
    {
      return static_cast<uint8>(16+static_cast<uint8>(service));
    }
    static std::optional<ReferenceOffer> ReadReferenceOffer(Player* player,PurchaseService service)
    {
      if (service==PurchaseService::Travel)
        return sIndividualProgression->ReadControlledTravelOffer(player);
      return sIndividualProgression->ReadControlledVanillaOffer(player,service);
    }
    static bool SameReferenceOffer(ReferenceOffer const& a,ReferenceOffer const& b)
    {
      return a.service==b.service && a.ceiling==b.ceiling && a.referenceGuid==b.referenceGuid &&
        a.preferenceRevision==b.preferenceRevision && a.authorizationRevision==b.authorizationRevision &&
        a.tariff.start==b.tariff.start && a.tariff.target==b.tariff.target &&
        a.tariff.subtotal==b.tariff.subtotal && a.tariff.surcharge==b.tariff.surcharge &&
        a.tariff.total==b.tariff.total && IndividualProgressionAltPurchase::SameSnapshot(a.before,b.before);
    }
    static std::string FormatOfferCopper(uint32 copper)
    {
      return std::to_string(copper/10000)+"g "+std::to_string(copper/100%100)+"s "+
        std::to_string(copper%100)+"c";
    }
#endif

    static bool HasPendingIdentityService(Player* player)
    {
      return player && (player->HasAtLoginFlag(AT_LOGIN_RENAME) ||
          player->HasAtLoginFlag(AT_LOGIN_CUSTOMIZE) ||
          player->HasAtLoginFlag(AT_LOGIN_CHANGE_RACE) ||
          player->HasAtLoginFlag(AT_LOGIN_CHANGE_FACTION));
    }

    static bool HasPendingControlledPurchase(Player* player)
    {
#if defined(COSMIC_CONTROLLED_RELOG_SAVE_API_VERSION) && COSMIC_CONTROLLED_RELOG_SAVE_API_VERSION >= 2
      return player && player->GetSession() && player->GetSession()->HasControlledRelogSavePending();
#else
      (void)player;
      return false;
#endif
    }

    static bool CanChooseReference(Player* player)
    {
#if defined(COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION) && COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 3
      return CanPreviewReferenceChange(player) && player->IsInWorld() &&
          !player->IsBeingTeleportedNear() && !player->IsBeingTeleportedFar() &&
          !HasPendingIdentityService(player) && !HasPendingControlledPurchase(player) &&
          (player->GetSession()->CanRequestManagedReferenceChoice()
#if COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 4
           || sConfigMgr->GetOption<bool>("CosmicAltProgression.ExperimentalLoginSnapshot",false)
#endif
          );
#else
      return false;
#endif
    }

    static bool CanPreviewReferenceChange(Player* player)
    {
#if defined(COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION) && COSMIC_MANAGED_REFERENCE_SESSION_API_VERSION >= 2
      return player && player->GetSession() && player->HasPaidExpansionSnapshotLoad() &&
          !player->GetSession()->IsHeadless() && player->GetSession()->GetSecurity()==SEC_PLAYER &&
          !player->IsGameMaster() && !sIndividualProgression->isGMAccount(player) &&
          sIndividualProgression->isNormalAccount(player) &&
          sConfigMgr->GetOption<bool>("CharacterServices.Enable",false) &&
          sConfigMgr->GetOption<bool>("CharacterServices.AltProgression.Enable",false);
#else
      return false;
#endif
    }

    bool UsesManagedProgressionMenu(Player* player) const
    {
      if (!player)
        return false;
#if defined(COSMIC_CACHED_PAID_EXPANSION_RECEIPT_API_VERSION) && COSMIC_CACHED_PAID_EXPANSION_RECEIPT_API_VERSION >= 4
      // A reload cannot restore a legacy debit path for an attached
      // experimental snapshot character.
      if (player->HasPaidExpansionSnapshotLoad())
        return true;
#endif
      if (sConfigMgr->GetOption<bool>("CharacterServices.AltProgression.Enable", false))
        return true;
#if defined(COSMIC_IP_PAID_EXPANSION_API_VERSION) && COSMIC_IP_PAID_EXPANSION_API_VERSION >= 1
      // Paid expansion access and the old direct tier grants must never
      // coexist for gated human characters.
      if (sIndividualProgression->IsPaidExpansionActive() && sIndividualProgression->isNormalAccount(player))
        return true;
#endif
      return false;
    }

    void ShowManagedProgressionStatus(Player* player)
    {
      uint8 raw = sIndividualProgression->GetPlayerProgressionFromQuests(player);
      ChatHandler chat(player->GetSession());
      chat.PSendSysMessage("Your recorded progression: {}.", GetProgressionTierName(raw));
#if defined(COSMIC_IP_PAID_EXPANSION_API_VERSION) && COSMIC_IP_PAID_EXPANSION_API_VERSION >= 1
      if (sIndividualProgression->IsPaidExpansionActive() && sIndividualProgression->isNormalAccount(player))
      {
        namespace E = IndividualProgressionExpansionPolicy;
        uint8 effective = sIndividualProgression->GetEffectiveProgression(player);
        if (effective != raw)
          chat.PSendSysMessage("Your current access is limited to {}.", GetProgressionTierName(effective));
        if (raw == E::VanillaFinalStage &&
            sIndividualProgression->CanPurchaseExpansion(player, static_cast<uint8>(E::Era::Tbc), 25000000) == E::PurchaseResult::AlreadyOwned)
          chat.PSendSysMessage("Your TBC access is recognised. Complete Into the Breach (10259) if still required for your character.");
      }
#endif
      ShowReferencePreference(player);
#if defined(COSMIC_IP_ALT_OBSERVATION_REPORT_API_VERSION) && COSMIC_IP_ALT_OBSERVATION_REPORT_API_VERSION >= 1
      if (CanPreviewReferenceChange(player))
      {
        auto observations=sIndividualProgression->ReadAltObservationReports(player);
        if (!observations)
          chat.PSendSysMessage("Saved milestone observations could not be verified.");
        else if (observations->empty())
          chat.PSendSysMessage("No other character has matching saved milestone observations.");
        else
        {
          chat.PSendSysMessage("Saved milestone observations (not verified reference eligibility):");
          for (auto const& report:*observations)
            chat.PSendSysMessage("{}: {}.", report.name,GetProgressionTierName(report.observedStage));
        }
      }
#endif
      chat.PSendSysMessage("Progression purchases are not currently available. No gold has been charged.");
    }

    void ShowReferencePreference(Player* player)
    {
      // Only an explicitly selected development mode with the managed
      // snapshot can read the candidate schema. Never query it in legacy
      // mode or interpret a failed query as an automatic selection.
#if defined(COSMIC_CACHED_PAID_EXPANSION_RECEIPT_API_VERSION) && COSMIC_CACHED_PAID_EXPANSION_RECEIPT_API_VERSION >= 4
      if (!sConfigMgr->GetOption<bool>("CharacterServices.AltProgression.Enable", false) ||
          !player->HasPaidExpansionSnapshotLoad()) return;
      namespace R = CharacterServicesAltReference;
      auto const buyer = player->GetGUID().GetCounter();
      auto const account = player->GetSession()->GetAccountId();
      // One consistent read of the persisted preference and current
      // ownership/name. This is presentation only, not earned evidence.
      QueryResult row = CharacterDatabase.Query(
          "SELECT r.mode,r.reference_guid,r.revision,ref.name FROM characters c "
          "LEFT JOIN ip_alt_reference r ON r.buyer_guid=c.guid "
          "LEFT JOIN characters ref ON ref.guid=r.reference_guid AND ref.account=c.account AND ref.deleteDate IS NULL "
          "WHERE c.guid={} AND c.account={} AND c.deleteDate IS NULL", buyer, account);
      ChatHandler chat(player->GetSession());
      if (!row || row->GetRowCount()!=1)
      {
        chat.PSendSysMessage("Your reference preference could not be read. No reference has been selected.");
        return;
      }
      auto* fields = row->Fetch();
      auto preference = R::DecodePreference(buyer,
          fields[0].IsNull() ? std::nullopt : std::optional<uint8>{fields[0].Get<uint8>()},
          fields[1].IsNull() ? std::nullopt : std::optional<uint32>{fields[1].Get<uint32>()},
          fields[2].IsNull() ? std::nullopt : std::optional<uint64>{fields[2].Get<uint64>()});
      if (!preference)
      {
        chat.PSendSysMessage("Your reference preference is invalid. No reference has been selected.");
        return;
      }
#if defined(COSMIC_IP_AUDITED_REFERENCE_API_VERSION)
      auto verified=sIndividualProgression->ReadAuditedReferenceReports(player);
      if (verified && preference->mode!=R::Mode::Unlinked)
      {
        auto it=preference->mode==R::Mode::Automatic?verified->begin():
          std::find_if(verified->begin(),verified->end(),[&](auto const& report){return report.guid==preference->guid;});
        if (it!=verified->end())
        {
          chat.PSendSysMessage("Reference: {} ({}, verified eligible {}).",it->name,
            preference->mode==R::Mode::Automatic?"automatic":"manual",GetProgressionTierName(it->eligibleStage));
          return;
        }
        chat.PSendSysMessage(preference->mode==R::Mode::Automatic?
          "Reference preference: automatic; no verified candidate is available.":
          "Reference preference: manual; the selected character is no longer verified. Choose another or return to automatic.");
        return;
      }
#endif
      switch (preference->mode)
      {
        case R::Mode::Automatic:
          chat.PSendSysMessage("Reference preference: automatic. Eligible characters have not yet been verified.");
          break;
        case R::Mode::Manual:
          if (fields[3].IsNull())
            chat.PSendSysMessage("Reference preference: manual. The saved character is no longer available on this account.");
          else
            chat.PSendSysMessage("Reference preference: {} (manual; eligibility not verified).", fields[3].Get<std::string>());
          break;
        case R::Mode::Unlinked:
          chat.PSendSysMessage("Reference preference: unlinked.");
          break;
      }
#endif
    }

    // Returns whether a standard service action (1-4) is enabled in the config.
    // Also acts as the valid-action guard: anything outside 1-4 returns false.
    bool IsStandardServiceEnabled(uint32 service)
    {
      switch (service)
      {
        case 1:
          return sConfigMgr->GetOption<bool>("CharacterServices.NameChange.Enable", false);
        case 2:
          return sConfigMgr->GetOption<bool>("CharacterServices.AppearanceChange.Enable", false);
        case 3:
          return sConfigMgr->GetOption<bool>("CharacterServices.RaceChange.Enable", false);
        case 4:
          return sConfigMgr->GetOption<bool>("CharacterServices.FactionChange.Enable", false);
        default:
          return false;
      }
    }

    // mod-individual-progression disables PROGRESSION_TBC_TIER_3 (value 11,
    // Zul'Aman), so the valid tier after PROGRESSION_TBC_TIER_2 (10) is
    // PROGRESSION_TBC_TIER_4 (12). Centralised here so the menu offer and the
    // purchase validation always agree on the single skipped tier.
    uint8 GetNextProgressionTier(uint8 currentTier)
    {
      if (currentTier == PROGRESSION_TBC_TIER_2)
        return PROGRESSION_TBC_TIER_4;
      return currentTier + 1;
    }

    // Validates a progression tier purchase without taking money or changing
    // state. Sends the player an explanatory message on each failure.
    bool CanPurchaseProgressionTier(Player* player, uint8 newTier)
    {
      if (!player || !player->GetSession())
          return false;

      uint8 currentTier = sIndividualProgression->GetPlayerProgressionFromQuests(player);
      uint8 maxAllowedTier = sConfigMgr->GetOption<uint8>("CharacterServices.ProgressionTier.MaxApplicableTier", 0);
      bool requireAccountUnlock = sConfigMgr->GetOption<bool>("CharacterServices.ProgressionTier.RequireAccountUnlock", true);

      // When RequireAccountUnlock is true (default), cap purchases at the account's
      // highest achieved tier. When false, the only ceiling is MaxApplicableTier (below).
      uint8 accountMaxTier = requireAccountUnlock
        ? sIndividualProgression->GetAccountProgression(player->GetSession()->GetAccountId())
        : PROGRESSION_WOTLK_TIER_5;

      // Cap the account's max tier by the configured maximum, if any
      if (maxAllowedTier > 0)
      {
        if (accountMaxTier > maxAllowedTier)
          accountMaxTier = maxAllowedTier;

        if (newTier > maxAllowedTier)
        {
          ChatHandler(player->GetSession()).PSendSysMessage("This progression tier is not available for purchase.");
          return false;
        }
      }

      // Only the immediate next tier may be purchased. This single check also
      // rejects already-owned tiers and any attempt to skip ahead, and it
      // correctly allows the 10 -> 12 step over the disabled tier 11.
      if (newTier != GetNextProgressionTier(currentTier))
      {
        ChatHandler(player->GetSession()).PSendSysMessage("You can only purchase the next progression tier.");
        return false;
      }

      // Cannot progress beyond what the account has unlocked elsewhere
      if (newTier > accountMaxTier)
      {
        ChatHandler(player->GetSession()).PSendSysMessage("You cannot progress beyond your account's maximum tier.");
        return false;
      }

      return true;
    }

    // Applies the progression tier and refreshes the player's phasing/adjustments
    // so the change takes effect without requiring a relog (mirrors `.ip set`).
    void ApplyProgressionTierPurchase(Player* player, uint8 newTier)
    {
      sIndividualProgression->ForceUpdateProgressionState(player, static_cast<ProgressionState>(newTier));
      sIndividualProgression->checkIPPhasing(player, player->GetAreaId());

      ChatHandler(player->GetSession()).PSendSysMessage("You have successfully progressed to {}.", GetProgressionTierName(newTier));
    }

    std::string GetTierIcon(uint8 tier)
    {
      switch (tier)
      {
        case PROGRESSION_START:
          return "Interface/Icons/inv_misc_map02";
        case PROGRESSION_MOLTEN_CORE:
          return "Interface/Icons/achievement_boss_ragnaros";
        case PROGRESSION_ONYXIA:
          return "Interface/Icons/achievement_boss_onyxia";
        case PROGRESSION_BLACKWING_LAIR:
          return "Interface/Icons/achievement_boss_nefarion";
        case PROGRESSION_PRE_AQ:
          return "Interface/Icons/inv_misc_qirajicrystal_05";
        case PROGRESSION_AQ_WAR:
          return "Interface/Icons/inv_misc_qirajicrystal_01";
        case PROGRESSION_AQ:
          return "Interface/Icons/achievement_boss_cthun";
        case PROGRESSION_NAXX40:
          return "Interface/Icons/achievement_boss_kelthuzad_01";
        case PROGRESSION_PRE_TBC:
          return "Interface/Icons/achievement_dungeon_karazhan";
        case PROGRESSION_TBC_TIER_1:
          return "Interface/Icons/achievement_boss_princemalchezaar_02";
        case PROGRESSION_TBC_TIER_2:
          return "Interface/Icons/achievement_boss_kael'thassunstrider_01";
        case PROGRESSION_TBC_TIER_4:
          return "Interface/Icons/achievement_boss_illidan";
        case PROGRESSION_TBC_TIER_5:
          return "Interface/Icons/achievement_boss_kiljaeden";
        case PROGRESSION_WOTLK_TIER_1:
          return "Interface/Icons/achievement_boss_kelthuzad_01";
        case PROGRESSION_WOTLK_TIER_2:
          return "Interface/Icons/achievement_boss_yoggsaron_01";
        case PROGRESSION_WOTLK_TIER_3:
          return "Interface/Icons/achievement_boss_anubarak_01";
        case PROGRESSION_WOTLK_TIER_4:
          return "Interface/Icons/achievement_boss_lichking";
        case PROGRESSION_WOTLK_TIER_5:
          return "Interface/Icons/achievement_boss_halion";
        default:
          return "Interface/Icons/inv_misc_questionmark";
      }
    }

    std::string GetProgressionTierName(uint8 tier)
    {
      switch (tier)
      {
        case PROGRESSION_START:
          return "Start";
        case PROGRESSION_MOLTEN_CORE:
          return "Molten Core";
        case PROGRESSION_ONYXIA:
          return "Onyxia's Lair";
        case PROGRESSION_BLACKWING_LAIR:
          return "Blackwing Lair";
        case PROGRESSION_PRE_AQ:
          return "Pre-AQ";
        case PROGRESSION_AQ_WAR:
          return "AQ War Effort";
        case PROGRESSION_AQ:
          return "Ahn'Qiraj";
        case PROGRESSION_NAXX40:
          return "Naxxramas (Vanilla)";
        case PROGRESSION_PRE_TBC:
          return "Pre-TBC";
        case PROGRESSION_TBC_TIER_1:
          return "TBC Tier 1";
        case PROGRESSION_TBC_TIER_2:
          return "TBC Tier 2";
        case PROGRESSION_TBC_TIER_4:
          return "TBC Tier 4";
        case PROGRESSION_TBC_TIER_5:
          return "TBC Tier 5";
        case PROGRESSION_WOTLK_TIER_1:
          return "WotLK Tier 1";
        case PROGRESSION_WOTLK_TIER_2:
          return "WotLK Tier 2";
        case PROGRESSION_WOTLK_TIER_3:
          return "WotLK Tier 3";
        case PROGRESSION_WOTLK_TIER_4:
          return "WotLK Tier 4";
        case PROGRESSION_WOTLK_TIER_5:
          return "WotLK Tier 5";
        default:
          return "Unknown Tier";
      }
    }

    // Progression tiers use a static, configurable per-tier cost. DynamicCost
    // scaling intentionally does not apply here (it only affects the standard
    // name/appearance/race/faction services via GetServiceCost).
    uint32 GetProgressionTierCost(uint8 tier)
    {
      std::string configOption = "CharacterServices.Cost.ProgressionTier." + std::to_string(tier);
      // Default cost is tier-dependent; higher tiers cost more
      uint32 defaultCost = 100 + (tier * 50);
      return sConfigMgr->GetOption<uint32>(configOption, defaultCost) * 10000;
    }

    uint32 GetServiceCost(Player* player, uint8 service)
    {
       bool dynamicCostEnabled = sConfigMgr->GetOption<bool>("CharacterServices.DynamicCost.Enable", false);
       double playerLevel = player->GetLevel();
       double dynamicRatio = (playerLevel / 80);
       switch (service)
       {
         case 1:
           {
             uint32 serviceCost = sConfigMgr->GetOption<uint32>("CharacterServices.Cost.NameChange", 25) * 10000;
             return dynamicCostEnabled ? dynamicRatio * serviceCost : serviceCost;
           }
         case 2:
           {
             uint32 serviceCost = sConfigMgr->GetOption<uint32>("CharacterServices.Cost.AppearanceChange", 50) * 10000;
             return dynamicCostEnabled ? dynamicRatio * serviceCost : serviceCost;
           }
         case 3:
           {
             uint32 serviceCost = sConfigMgr->GetOption<uint32>("CharacterServices.Cost.RaceChange", 100) * 10000;
             return dynamicCostEnabled ? dynamicRatio * serviceCost : serviceCost;
           }
         case 4:
           {
             uint32 serviceCost = sConfigMgr->GetOption<uint32>("CharacterServices.Cost.FactionChange", 250) * 10000;
             return dynamicCostEnabled ? dynamicRatio * serviceCost : serviceCost;
           }
         default:
           return 250 * 10000;
       }
    }
};

void AddCharacterServicesScripts()
{
    new CharacterServices();
};
