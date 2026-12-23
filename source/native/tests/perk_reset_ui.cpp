#include "../src/PerkResetUI.h"
#include <cstdlib>
#include <iostream>

namespace N=hazePerkResetUI;
using Ticket=N::Ticket;
struct Foreign final:RE::IMessageBoxCallback { int calls{};void Run(std::uint8_t)override{++calls;} };
int main() {
    int checks=0;auto check=[&](bool v){if(!v)std::abort();++checks;};
    RE::UI ui;SKSE::TaskInterface tasks;RE::UI::instance=&ui;SKSE::tasks=&tasks;
    auto clear=[&] {
        N::invalidate();tasks.drain();
        {const RE::BSSpinLockGuard guard{RE::MessageBoxMenu::GetQueueLock()};
         auto& q=RE::MessageBoxMenu::GetQueue();while(!q.empty())RE::MessageBoxMenu::RemoveMessageFromQueue(q.back());}
        N::ownedCallback.reset();N::ownedTicket=0;
        ui.journalOpen=true;ui.journalAvailable=true;ui.messageOpen=false;
        ui.journal->uiMovie=std::make_shared<int>(1);
        ui.box->data.isPopulated=false;ui.box->uiMovie=std::make_shared<int>(1);
        RE::UI::instance=&ui;SKSE::tasks=&tasks;RE::MessageBoxMenu::rejectCreate=false;RE::MessageBoxMenu::createCalls=0;SKSE::source.events.clear();
        SKSE::Translation::available=true;SKSE::Translation::cancelLabel="Cancel";
    };
    auto begin=[&] {auto t=N::begin(nullptr);check(t>0);return static_cast<Ticket>(t);};
    auto show=[&] {ui.messageOpen=true;ui.box->data.isPopulated=true;N::observeMenu(RE::MessageBoxMenu::MENU_NAME,true);tasks.drain();};
    auto click=[&](std::uint8_t button) {
        RE::BSTSmartPointer<RE::IMessageBoxCallback> cb;
        {const RE::BSSpinLockGuard guard{RE::MessageBoxMenu::GetQueueLock()};
         auto data=RE::MessageBoxMenu::GetQueue().back();cb=data->callback;RE::MessageBoxMenu::RemoveMessageFromQueue(data);}
        ui.messageOpen=!RE::MessageBoxMenu::GetQueue().empty();ui.box->data.isPopulated=ui.messageOpen;
        cb->Run(button);
    };
    clear();SKSE::tasks=nullptr;check(N::begin(nullptr)==-1);SKSE::tasks=&tasks;
    auto t=begin();RE::UI::instance=nullptr;tasks.drain();check(N::status(nullptr,t)==-2);
    check(SKSE::source.events.size()==1&&SKSE::source.events.back().ticket==std::to_string(t)&&SKSE::source.events.back().result==-2);
    clear();ui.journal->uiMovie.reset();t=begin();tasks.drain();check(N::status(nullptr,t)==-2&&RE::MessageBoxMenu::createCalls==0);
    clear();auto foreign=std::make_shared<Foreign>();RE::MessageBoxMenu::GetQueue().push_back(new RE::MessageBoxData{foreign});ui.messageOpen=true;
    t=begin();tasks.drain();check(N::status(nullptr,t)==-3&&RE::MessageBoxMenu::createCalls==0);check(foreign->calls==0&&RE::MessageBoxMenu::GetQueue().size()==1);
    clear();RE::MessageBoxMenu::rejectCreate=true;t=begin();tasks.drain();check(N::status(nullptr,t)==-4);check(!N::consume(nullptr,t,true));
    clear();ui.messageOpen=true;ui.box->data.isPopulated=true;
    t=begin();tasks.drain();check(N::status(nullptr,t)==-3&&RE::MessageBoxMenu::createCalls==0); // Old movie, empty queue.
    clear();t=begin();tasks.drain();ui.messageOpen=true;ui.box->data.isPopulated=true;
    check(N::status(nullptr,t)==1);tasks.drain();check(N::status(nullptr,t)==1);tasks.drain();
    click(0);check(N::status(nullptr,t)==-5&&!N::consume(nullptr,t,true)); // Accepted create, no opening event.
    clear();t=begin();tasks.drain();check(N::status(nullptr,t)==1);tasks.drain();click(0);check(N::status(nullptr,t)==-5);check(!N::consume(nullptr,t,true));
    // Both SkyUI selection-state conventions use the same engine-owned path;
    // production never queries or writes either private state.
    for(int selectionState:{5,6}) {
        (void)selectionState;clear();t=begin();check(N::begin(nullptr)==-6);tasks.drain();
        check(RE::MessageBoxMenu::createCalls==1&&N::status(nullptr,t)==1);tasks.drain();
        show();check(N::status(nullptr,t)==2);tasks.drain();
        click(0);check(N::status(nullptr,t)==4);
        check(SKSE::source.events.back().name=="HazePerkResetConfirmationResult"&&SKSE::source.events.back().ticket==std::to_string(t)&&SKSE::source.events.back().result==1);
        check(!N::consume(nullptr,t,false)&&N::consume(nullptr,t,true)&&!N::consume(nullptr,t,true));
    }
    clear();t=begin();tasks.drain();show();click(1);check(N::status(nullptr,t)==3);check(N::consume(nullptr,t,false)&&!N::consume(nullptr,t,true));
    clear();t=begin();tasks.drain();show();
    check(RE::MessageBoxMenu::GetQueue().back()->isCancellable&&RE::MessageBoxMenu::GetQueue().back()->cancelButtonIndex==1);
    click(static_cast<std::uint8_t>(RE::MessageBoxMenu::GetQueue().back()->cancelButtonIndex));check(N::status(nullptr,t)==3&&!N::consume(nullptr,t,true));
    for(const auto* label:{"Cancel","취소","Abbrechen"}) {
        clear();SKSE::Translation::cancelLabel=label;t=begin();tasks.drain();
        check(RE::MessageBoxMenu::lastButtons.size()==2&&RE::MessageBoxMenu::lastButtons[1]==label);
    }
    clear();SKSE::Translation::available=false;t=begin();tasks.drain();check(RE::MessageBoxMenu::lastButtons[1]==HZT("취소"));
    clear();t=begin();N::cancelTicket(nullptr,t);tasks.drain();check(RE::MessageBoxMenu::createCalls==0&&N::status(nullptr,t)==3);
    clear();t=begin();tasks.drain();show();auto oldCallback=N::ownedCallback;
    N::cancelTicket(nullptr,t);tasks.drain();check(N::status(nullptr,t)==3&&RE::MessageBoxMenu::GetQueue().size()==1); // No force hide.
    const auto busy=begin();tasks.drain();check(N::status(nullptr,busy)==-3);check(RE::MessageBoxMenu::GetQueue().size()==1);
    click(0);check(!N::consume(nullptr,t,true));
    auto current=begin();tasks.drain();show();oldCallback->Run(0);N::cancelTicket(nullptr,t);
    check(N::status(nullptr,current)==2&&!N::consume(nullptr,t,true));tasks.drain();click(0);check(N::consume(nullptr,current,true));
    clear();t=begin();tasks.drain();show();
    foreign=std::make_shared<Foreign>();RE::MessageBoxMenu::GetQueue().push_back(new RE::MessageBoxData{foreign});
    N::cancelTicket(nullptr,t);tasks.drain();check(RE::MessageBoxMenu::GetQueue().size()==1&&RE::MessageBoxMenu::GetQueue().back()->callback==foreign&&foreign->calls==0);
    check(!RE::MessageBoxMenu::GetQueue().back()->isCancellable&&RE::MessageBoxMenu::GetQueue().back()->cancelButtonIndex==-1);
    clear();t=begin();tasks.drain();show();N::invalidate();tasks.drain();click(0);check(!N::consume(nullptr,t,true));
    clear();t=begin();tasks.drain();ui.journalOpen=false;N::observeMenu(RE::JournalMenu::MENU_NAME,false);tasks.drain();check(N::status(nullptr,t)==3&&!N::consume(nullptr,t,true));
    clear();t=begin();tasks.drain();ui.box->uiMovie.reset();show();check(N::status(nullptr,t)==1);tasks.drain();check(!N::consume(nullptr,t,true));
    // Public foreign SkyUI close events are never subscribed to by production.
    auto before=N::status(nullptr,t);SKSE::ModCallbackEvent foreignEvent{"SKICP_messageDialogClosed","",1.f,nullptr};SKSE::source.SendEvent(&foreignEvent);
    check(N::status(nullptr,t)==before&&!N::consume(nullptr,t,true));tasks.drain();clear();
    std::cout<<"Perk reset production UI host fixture: "<<checks<<" checks passed\n";
}
