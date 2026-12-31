# What the sessions reach

Written by `python3 tools/coverage.py`: the port replaying every session of `tests/replay/`, each as in DOS. The sessions
prove the port equal to DOS only in the code they run. A function listed under "Never run" is unproved.

| Part | Functions run | Lines run |
|---|---|---|
| **The game** | 1,749 of 2,300 (76%) | 23,393 of 32,341 (72%) |
| items, people and combat (`source/ITEM/`) | 436 of 522 (83%) | 4,621 of 5,871 (78%) |
| the engine and its windows (`source/U8/`) | 1,198 of 1,632 (73%) | 17,107 of 24,131 (70%) |
| sound (`source/SOUND/`) | 70 of 83 (84%) | 1,132 of 1,377 (82%) |
| the resource cache (`source/XCACHE/`) | 43 of 60 (71%) | 519 of 933 (55%) |
| usecode (`source/UNK/`) | 2 of 3 (66%) | 14 of 29 (48%) |
| **The makers' tools, and what runs only when something is broken** | 55 of 246 (22%) | 392 of 3,439 (11%) |

The scripts of the game (usecode) can call 242 of its functions; 217 ran.

A function that is never run is not always one a player could reach: some are called by nothing that was shipped.

## Never run: what scripts can call

`Camera::move_rel`, `Egg::setEggYRange`, `IsAvatarInCombat`, `Item::animGetHit`, `Item::calledFromAnim`, `Item::isAbove`, `Item::isCompletelyOn`, `Item::removeContents`, `Item::setGlobNum`, `Item::setNpcArray`, `Item::setUnkEggType`, `MonsterEgg::setActivity`, `MonsterEgg::setMonId`, `MonsterEgg::setShapeType`, `Npc::getNpcSlot`, `Plaque::read`, `SetAvatarInCombat`, `SetTimeInMinutes`, `SetTimeInSeconds`, `TimeInSeconds`, `TonysBalls`, `_main`, `canGetThere`, `setRef`, `strToNum`

## Never run: the game

- `source/ITEM/BOOK.C`: `BookGump::commandPrivate`
- `source/ITEM/COMBIN.C`: `Combinable::give`
- `source/ITEM/CONTAIN.C`: `Container::findItem`, `Container::countItems`
- `source/ITEM/EGG.C`: `Egg::setEggYRange`
- `source/ITEM/GLOB.C`: `GlobExpander::flushGlob`, `GlobExpander::countItems`
- `source/ITEM/GRAVE.C`: `GraveGump::commandPrivate`, `Plaque::bc_read`
- `source/ITEM/GUARDIAN.C`: `WorldPoint::operator==`
- `source/ITEM/ITEM.C`: `Item::setX`, `Item::setY`, `Item::setNext`, `Item::setNpcNum`, `Item::setNpcArray`, `Item::setUnkEggType`, `Item::setGlobNum`, `Item::removeContents`, `Item::move`, `Item::isCompletelyOn`, `Item::isAbove`, `Item::calledFromAnim`, `Item::animGetHit`, `UnstunNpc::pop`, `Item::preload`
- `source/ITEM/ITEMCACH.C`: `ItemCache::saveNpcs`, `ItemCache::loadNpcs`, `ItemCache::reloadMapLevel`, `ItemCache::~ItemCache`, `ItemCache::pop`, `ItemCache::countFreeNodes`, `ItemCache::countFreeNpcs`, `ItemCache::verifyFailed`, `ItemCache::dumpCache`, `setCantSaveGameFlag`
- `source/ITEM/ITEMDATA.C`: `ItemData::~ItemData`
- `source/ITEM/ITEMFIND.C`: `ItemFinder::ItemFinder`, `RegionItemFinder::RegionItemFinder`, `AreaItemFinder::init`
- `source/ITEM/MAPFILE.C`: `RegionFile::numItems`
- `source/ITEM/MONEGG.C`: `MonsterEgg::setMonId`, `MonsterEgg::setActivity`, `MonsterEgg::setShapeType`, `MonsterEgg::setNumMonsters`, `MonsterEgg::setProb`
- `source/ITEM/NPC.C`: `uninitNpcs`, `Npc::uninit`, `Npc::getNpcSlot`, `Npc::isPoisoned`, `Npc::setPoisoned`, `Npc::clrPoisoned`, `Npc::setInvincible`, `Npc::isAscending`, `Npc::setAscending`, `Npc::clrAscending`, `Npc::isDescending`, `Npc::setDescending`, `Npc::clrDescending`, `Npc::clrAnimLock`, `Npc::legal_create`, `Npc::legal_create`, `Npc::setActivity`, `SetAvatarInCombat`, `IsAvatarInCombat`, `getSex`, `Avatar::setLanguage`, `avatarDotMusic`, `avatarDotGetLanguage`, `avatarDotIsInCombat`
- `source/ITEM/NPC.H`: `BlockEnd::BlockEnd`, `BlockStart::BlockStart`, `Burn::Burn`, `GiveItem::GiveItem`, `FallRecDmg::FallRecDmg`, `FallRecHurt::FallRecHurt`, `AltitudeFall::AltitudeFall`, `SwingWeapon2::SwingWeapon2`, `HighReach::HighReach`, `MidReach::MidReach`, `LowReach::LowReach`, `RunningLeap::RunningLeap`, `Retreat::Retreat`
- `source/ITEM/PRELOAD.C`: `MapItem::MapItem`
- `source/ITEM/SCRIT.C`: `SearchCriteria::operator+=`
- `source/ITEM/TYPE.C`: `TypeFlag::init`, `TypeObject::getTypeName`
- `source/SOUND/DSFXMAN.C`: `SpeakerManager::postLoad`, `singlePlay`, `playAmbientSFX`, `playAmbientSFX`, `discardSFX`, `rewindSFX`, `sndSETPASSTOPROTVEC`, `sndSETREALPROTVEC`
- `source/SOUND/SNDMGR.C`: `SoundBlasterExitListHook`, `SndMgr::rewind`, `SndMgr::release_ambient`, `SndMgr::set_pitch`
- `source/SOUND/SONARC.C`: `incPtr`
- `source/U8/AHEADER.C`: `AnimHeader::isData`
- `source/U8/AHEADER.H`: `AnimHeader::setAnim`, `AnimHeader::clearAnim`
- `source/U8/AMUSIC.CPP`: `Music::Music_halt`, `Music::resume`, `Music::pause`, `Music::reset`, `Music::status`, `musicStatus`, `musicPause`, `musicResume`, `musicReset`
- `source/U8/ANIM.C`: `waitForKey`, `getAvatarStatus`, `createItem`, `f1key`, `f2key`, `f3key`, `f4key`, `f5key`, `toggleInterruptDebug`, `shiftF8Key`, `ctrlF8Key`, `altF8Key`, `ctrlF1Key`, `ctrlF2Key`, `ctrlF3Key`, `ctrlF4Key`, `ctrlF5Key`, `shiftF1Key`, `createNearAvatar`, `shiftF2Key`, `shiftF3Key`, `shiftF4Key`, `shiftF5Key`, `altF1Key`, `altF2Key`, `altF3Key`, `altF4Key`, `altF5Key`
- `source/U8/ANIMCACH.C`: `AnimCache::closeFile`, `AnimCache::isAnimInExistence`
- `source/U8/ANIMFILE.C`: `AnimFile::AnimFile`, `AnimFile::initialize`, `AnimFile::load`, `AnimFile::save`, `AnimFile::optimize`, `AnimFile::setAnimHeader`, `AnimFile::createHeader`, `AnimFile::clearHeader`, `AnimFile::setFilename`
- `source/U8/ANODE.C`: `AnimNode::initialize`
- `source/U8/ARTLESS.C`: `NewGump::commandKeyboard`, `PanelGump::u8_printf`
- `source/U8/ASTREAM.C`: `AnimStream::setAnimNode`
- `source/U8/BARK.C`: `DorkProcess::process`, `BarkTest`, `BarkGump::commandPrivate`, `f6key`
- `source/U8/BASECAM.C`: `BaseCamera::initPalette`, `BaseCamera::flipVideoMode`, `BaseCamera::show`, `BaseCamera::show`, `BaseCamera::slam`
- `source/U8/BUTTON.C`: `RawButton::commandMouseRight`, `CycleButton::CycleButton`, `ActivatorButton::commandMouseLeft`, `ActivatorButton::commandMouseMovement`, `ActivatorButton::commandNoEvents`
- `source/U8/CAFONT.C`: `CacheFont::height`
- `source/U8/CAMERA.C`: `CameraProcess::fail`, `SwapInt`, `Line`, `ScrollProcess::ScrollProcess`, `ScrollProcess::process`, `Camera::drawBounds`, `Camera::move_rel`
- `source/U8/chargen.c`: `CharacterGenerator::writeChar`, `CharacterGenerator::writeString`, `CharacterGenerator::makeString`
- `source/U8/COLBUF.C`: `CollisionBuffer::get`, `CollisionBuffer::getCell`, `CollisionBuffer::scanAreaCell`, `CollisionBuffer::isSupported`
- `source/U8/COMBATBR.C`: `WaitForVictim::process`, `WaitForVictim::interruptHandler`
- `source/U8/COMBOBOX.C`: `ListBoxGump::getSelected`, `ComboBox::ComboBox`, `ComboBox::~ComboBox`, `ComboBox::commandPrivate`, `ComboBox::getSelected`
- `source/U8/CONTGUMP.C`: `Event::isCtrl`, `ctrlF6Key`, `ContainerGumpBox::commandMouseMovement`, `ContainerGump::commandPrivate`
- `source/U8/DISPATCH.C`: `AccurateTimer::isTiming`, `AccurateTimer::getTicks`, `keyWaiting`, `Dispatcher::sendInFuture`, `Dispatcher::badEvent`, `Dispatcher::suspend`, `Dispatcher::resume`, `Dispatcher::getNextRecordedEvent`, `Dispatcher::recordEvent`
- `source/U8/DLIST.C`: `AnimItem::AnimItem`, `DisplayList::draw`, `DisplayList::writeDebugInfo`, `DisplayListNode::compare`, `DisplayListNode::link`
- `source/U8/DLIST.H`: `DisplayListNode::nodetype`, `DisplayListNode::draw`, `DisplayListNode::is_target`, `DisplayListNode::getReferent`, `DisplayListNode::cleanup`, `DisplayListNode::isTranslucent`, `DL_ShadowSquareNode::compare`
- `source/U8/DLITEM.C`: `DL_ItemNode::include_area`
- `source/U8/DRAGGUMP.H`: `DrgNewGump::draw`
- `source/U8/EDITEM.C`: `EditorItem::set`, `EditorItem::update`, `EditorItem::click`, `EditorItem::setDefault`
- `source/U8/EVENT/CMEVENT.C`: `MouseEventChronicler::MouseEventChronicler`, `MouseEventChronicler::get_last_write`, `MouseEventChronicler::handle`, `MouseEventInspector::poll`, `MouseEventInspector::poll`, `MouseEventInspector::check_was_moved`
- `source/U8/EVENT/CMSELECT.C`: `MouseSelectEvent::MouseSelectEvent`, `MouseSelectChronicler::MouseSelectChronicler`, `MouseSelectInspector::poll`
- `source/U8/EVENT/CTMPOINT.C`: `TMMousePointer::map_to`, `TMMousePointer::getFrame`
- `source/U8/EVENT/CTRACKER.C`: `Tracker::set_area`, `Tracker::report_area`, `SetArea`
- `source/U8/FILE/CFILE.C`: `SimpleVirtualString::SimpleVirtualString`, `SimpleVirtualString::~SimpleVirtualString`, `TranslateMode`, `BaseFile::fileError`, `BaseFile::eof`, `BaseFile::remove`, `BaseFile::bc_rename`, `BaseFile::openAppend`, `BaseFile::readString`, `BaseFile::getTime`, `BaseFile::readable`, `BaseFile::writeable`, `BaseFile::executable`, `BaseFile::setSize`, `BaseFile::setFilename`
- `source/U8/FILE/CSHRFILE.C`: `SharedFile::SharedFile`, `SharedFile::lock`, `SharedFile::unlock`, `QuickExclusiveSharedFile::QuickExclusiveSharedFile`, `QuickExclusiveSharedFile::~QuickExclusiveSharedFile`, `RecordLock::RecordLock`, `RecordLock::~RecordLock`
- `source/U8/FILE/FILESPEC.C`: `FileSpec::isYounger`, `FileSpec::isYounger`, `FileSpec::getDate`, `FileSpec::clear`
- `source/U8/FLAG.C`: `GlobalFlag::destroy`, `GlobalFlag::findFlag`
- `source/U8/FLEX/FASTFLEX.C`: `FastFlex::create`, `FastFlex::setIndex`
- `source/U8/FLEX/FLEX.C`: `Index::operator==`, `FlexFile::setLabel`, `FlexFile::getLabel`, `FlexFile::verifyChecksum`, `FlexFile::verifyIndexes`
- `source/U8/FLEX/STEPFLEX.C`: `StepFlexFile::~StepFlexFile`, `StepFlexFile::changeRecordLen`
- `source/U8/FONT.C`: `Font::print`, `Font::u8_printf`, `Font::u8_printf`, `CurrentFont::CurrentFont`, `CurrentFont::~CurrentFont`
- `source/U8/GAMETIME.C`: `TimeInGameLoops`, `TimeInSeconds`, `SetTimeInSeconds`, `SetTimeInMinutes`
- `source/U8/GRANTPEA.C`: `createNpc`
- `source/U8/GRAPHICS/CPALETTE.C`: `PaletteData::init`, `PaletteData::grab`, `PaletteData::grab`, `PaletteData::set`, `Palette::fade_to_color`, `Palette::fade_from_color`
- `source/U8/GRAPHICS/CPALETTE.H`: `PaletteData::PaletteData`
- `source/U8/GRAPHICS/CRECT.C`: `Rect::contains`
- `source/U8/GRAPHICS/CSHAPE.C`: `Shape::Shape`, `Shape::Shape`, `Shape::Shape`, `Shape::Shape`, `Shape::Shape`, `Shape::set_shape`, `Shape::get_rect`, `Shape::draw`, `Shape::move`, `Shape::move_absolute`, `Shape::clear_back`, `GraphicPoint::draw`, `GraphicPoint::hide`, `GraphicPoint::move`, `GraphicPoint::draw`
- `source/U8/GRAPHICS/CVPORT.C`: `Vport::copy_to`, `Vport::fill`, `Vport::fill`, `Vport::copy_to`
- `source/U8/GRAPHICS/CYTABLE.C`: `GraphicYtable::verify_ytable`
- `source/U8/GRAPHICS/CYTABLE.H`: `GraphicYtable::u8_free`
- `source/U8/GRAVITY.H`: `ResultProcess::process`
- `source/U8/INIT.C`: `FileHandleExtender::uninit`, `FileHandleExtender::~FileHandleExtender`, `UNINITFILEHANDLEEXTENDER`, `controlBreakHandler`, `tell`
- `source/U8/INTER.C`: `strToNum`, `Data::operator=`
- `source/U8/IRGUMP.C`: `ItemRelativeGump::sort`, `ItemRelativeGump::notifyDestroyed`, `ItemRelativeGump::commandMouseBoth`, `ItemRelativeGump::commandMouseRight`
- `source/U8/KERNEL.C`: `Kernel::error`, `Kernel::killProcessSpecifiedPTypes`, `Kernel::setCurrentLinearScanPid`, `Kernel::sendMessage`, `Kernel::isRealInterrupt`, `Kernel::getRegsStructure`, `Kernel::checkIntegrity`, `Kernel::checkAccumulator`
- `source/U8/KTEXTED.C`: `KillerTextEditGump::clearText`, `KillerTextEditGump::nullLine`, `KillerTextEditGump::findLastSpace`, `KillerTextEditGump::findFirstSpace`, `KillerTextEditGump::deleteChar`, `KillerTextEditGump::printLine`, `KillerTextEditGump::printText`, `KillerTextEditGump::nullToEnd`, `UnkSymbolEditor::UnkSymbolEditor`, `UnkSymbolEditor::commandKeyboard`, `InputInt::InputInt`, `InputInt::commandKeyboard`
- `source/U8/MAIN.C`: `kernelDump`, `displayHelp`, `performCheatCheck`, `PatchFlexFile::grabHeader`
- `source/U8/MAIN.H`: `PatchFlexFile::PatchFlexFile`
- `source/U8/MAINMENU.C`: `DispatchMainMenu`
- `source/U8/MEM/CMEMHNDP.C`: `MemHandle::alloc`, `MemHandle::alloc`, `MemHandle::copy`
- `source/U8/MENU.C`: `MenuGump::getColor`, `PureMenuItemGump::getText`, `PureMenuItemGump::setText`, `MenuGump::restore`, `operator+`, `operator+`, `operator+`, `operator+`, `operator+`, `operator+`, `MenuItemGump::MenuItemGump`, `MenuItemGump::draw`, `MenuItemGump::getDim`, `CheckMenuItemGump::commandMouseLeft`, `CheckMenuItemGump::draw`, `SelectMenuItemGump::commandPrivate`, `MenuGump::draw`, `MenuGump::findMenuItem`, `MenuGump::setColor`, `PullDownGump::PullDownGump`, `PullDownGump::addMenuItem`, `PullDownGump::commandPrivate`, `MenuBarGump::MenuBarGump`, `MenuBarGump::addMenuItem`, `MenuBarGump::commandPrivate`, `MenuLineGump::draw`, `MenuLineGump::getDim`
- `source/U8/MISC/CBIOS.C`: `conputs`, `congetkey`, `congetcursor`, `consetcursor`, `congetscans`, `consetscans`, `dosputs`
- `source/U8/MISC/CDLIST.C`: `DoubleLinkedList::addToHead`, `DoubleLinkedList::insertAfter`, `DoubleLinkedList::moveAfter`, `DoubleLinkedList::moveBefore`, `DoubleLinkedList::moveToHead`, `DoubleLinkedList::count`
- `source/U8/MISC/CLLIST.C`: `LinkedList::addToHead`, `LinkedList::insertAfter`, `LinkedList::count`
- `source/U8/MLIST.C`: `List::isInList`, `List::isPidInList`
- `source/U8/MONDATA.C`: `DataTable::getNumMonsterRecords`
- `source/U8/MUSICFLS.CPP`: `Music::load_global_timbre`
- `source/U8/NEWGUMP.C`: `NewGumpList::operator[]`, `NewGumpList::hasInstance`, `NewGump::sendInFuture`, `NewGump::badEvent`, `NewGump::brattsApprove`
- `source/U8/OCCLUDE.C`: `Zbuffer::~Zbuffer`
- `source/U8/PAGAN.C`: `MakeSemi::process`
- `source/U8/PAL.C`: `ProcessInterrupt::interruptHandler`, `FadeProcess::load`, `TransformPalette::save`, `TransformPalette::addPal`, `TransformPalette::removePal`, `resetU8Palette`
- `source/U8/PATHFIND.C`: `canGetThere`, `canGetThere`
- `source/U8/PREAMBLE.C`: `RestoreMusicProcess::fail`
- `source/U8/PROCESS.C`: `Process::operator delete`, `Process::makeDependencyList`, `Process::push`, `Process::cpush`, `Process::cthen`, `Process::push`, `Process::sendMessage`, `Process::sendMessage`, `Process::clrLinearProcess`, `Process::allocate`, `Process::deallocate`, `ProcessInterrupt::doNotNotifyOfDeath`, `ProcessInterrupt::connectToIntHandler`, `ProcessInterrupt::disconnectFromIntHandler`, `ProcessRealTime::clrSafeInterrupt`
- `source/U8/PROCMON.C`: `ProcessMonitor::process`, `ProcessMonitor::interruptHandler`, `ProcessMonitor::turnOn`, `ProcessMonitor::turnOff`
- `source/U8/SCRATCHM.C`: `trace`
- `source/U8/SLIDER.H`: `SliderGump::commandMouseLeft`
- `source/U8/STATGUMP.C`: `closeStatusGump`, `openStatusGump`, `AvatarStatusGump::AvatarStatusGump`, `AvatarStatusGump::~AvatarStatusGump`, `AvatarStatusGump::commandMouseLeft`, `AvatarStatusGump::draw`
- `source/U8/STATREST.C`: `Avatar::getEffectiveStr`, `Process::receiveMessage`, `ProcessInterrupt::checkInterrupt`
- `source/U8/SYSTEM/LSYSTEM.C`: `LargeGameSystem::remove`
- `source/U8/SYSTEM/SYSTEM.C`: `RawSystem::exit_code`
- `source/U8/SYSTIMER.C`: `SystemTimer::wait`, `SystemTimer::process`
- `source/U8/TARGGUMP.C`: `TargetGump::TargetGump`, `TargetGump::TargetGump`, `TargetGump::commandKeyboard`
- `source/U8/TEXT/CWRKSTR.C`: `SimpleVirtualString::concatenate`, `SimpleVirtualString::empty`, `SimpleVirtualString::operator=`, `SimpleVirtualString::operator+=`, `SimpleVirtualString::swap`, `SimpleVirtualString::assemble`, `SimpleVirtualString::operator--`
- `source/U8/TEXTGUMP.C`: `WindowGump::deactivate`, `WindowGump::activate`, `WindowGump::moveCursor`, `Scroller::Scroller`, `Scroller::isVis`, `operator+`, `operator+`, `TextMenuLineGump::TextMenuLineGump`, `TextMenuLineGump::draw`, `TextMenuLineGump::getDim`, `TextCheckMenuItemGump::commandMouseLeft`, `TextCheckMenuItemGump::draw`
- `source/U8/TEXTGUMP.H`: `WindowFrame::setFrameChars`, `TextCheckMenuItemGump::TextCheckMenuItemGump`
- `source/U8/U8DISPAT.C`: `TMMousePointer::~TMMousePointer`, `U8GumpShapeDrawer::~U8GumpShapeDrawer`, `U8Dispatcher::uninit`
- `source/U8/U8SBAR.C`: `U8ScrollBar::getPos`, `U8ScrollBar::setRange`
- `source/U8/U8SBAR.H`: `U8Thumb::incThumb`, `U8Thumb::decThumb`
- `source/U8/U8YESNO.H`: `U8YesNoGump::commandMouseLeft`
- `source/U8/UPROCESS.C`: `mangleName`, `enumMangle`, `reloadUnk`, `RoutineIndex::RoutineIndex`, `RoutineIndex::getNumFree`, `RoutineIndex::~RoutineIndex`, `setRef`
- `source/U8/URANDOM.C`: `urandomize`
- `source/U8/WAIT.C`: `FailWait::interruptHandler`, `Timer::stop`, `Timer::start`, `Timer::interruptHandler`, `AccurateTimer::AccurateTimer`, `AccurateTimer::stop`, `AccurateTimer::start`, `AccurateTimer::interruptHandler`
- `source/U8/WAIT.H`: `FailWait::FailWait`, `AccurateTimer::process`
- `source/U8/WORLD.C`: `CheatNpc::CheatNpc`, `CheatNpc::getMap`, `InputWindowGump::getString`, `InputWindowGump::getChar`, `CheatWindow::resetMenu`, `TestScreen::TestScreen`, `TestScreen::commandPrivate`, `TestScreen::draw`, `World::shutdown`, `World::saveAndExit`, `leapOnTheMove`, `World::getTargetCoords`, `targetCoords`, `drawDiamond`, `drawShadowRect`, `drawFootpadExtents`
- `source/U8/WPNCACHE.C`: `WeaponCache::setWeaponType`, `WeaponCache::setOverlayIndex`, `WeaponCache::flush`
- `source/U8/YAMM.C`: `uninitYamm`, `Yamm::heyMan`, `Yamm::damn`, `Yamm::shazamm`, `Yamm::load`, `Yamm::save`, `YammList::setElement`, `printYammLongList`, `printYammIntList`, `printYammStringList`, `f7key`, `f10key`
- `source/U8/ZSEARCH.C`: `Searcher::findFirst`, `Searcher::findNext`, `Searcher::~Searcher`
- `source/UNK/UNITFILE.C`: `UnitFile::load`
- `source/XCACHE/CACHE.C`: `verifyCache`, `profileCache`, `dump`, `CacheNodePtr::externalDeallocate`, `CacheNodePtr::verifyFailed`, `CacheNodePtr::verify`, `CacheNodePtr::dumpCache`, `CacheNodePtr::dump`, `CacheNodePtr::profileCache`, `CacheNodePtr::getPercentFull`, `CacheNodePtr::save`, `CacheNodePtr::load`
- `source/XCACHE/FLEXHAND.C`: `FlexShapeHandler::~FlexShapeHandler`
- `source/XCACHE/SHAPHAND.C`: `ShapeHandler::get`, `ShapeHandler::verify`, `ShapeHandler::flushType`, `ShapeHandler::flushFrame`

## Never run: the makers' tools and broken things

- `source/U8/APPDEBUG.C`: `standardDebug`, `applicationOutOfMemory`
- `source/U8/BALLS.C`: `Explode::Explode`, `Explode::process`, `Ball::Ball`, `Ball::init`, `Ball::process`, `Ball::cantMove`, `Ball::generateChild`, `Ball::reflect`, `Ball::addSpeed`, `Ball::explode`, `TonysBalls`
- `source/U8/DEBUGGER.C`: `Debugger::Debugger`, `Debugger::lineChange`, `Debugger::addBreakPoint`, `Debugger::removeBreakPoint`, `Debugger::getNextBreak`, `Debugger::isBreakPointAt`, `Debugger::pushFile`, `Debugger::pushFile`, `Debugger::popFile`, `Debugger::stepOver`, `Debugger::reset`, `Debugger::currentFile`, `Debugger::atBreakPoint`, `Debugger::graphicVideoMode`
- `source/U8/DEBUGGER.H`: `Debugger::getCurrentInfo`
- `source/U8/DEBUGUMP.C`: `WindowGump::setColor`, `SourceDebugger::atBreakPoint`, `SourceDebugger::takeControl`, `DebugScroller::DebugScroller`, `DebugScroller::cursorGotoOrigin`, `DebugScroller::scrollTo`, `DebugScroller::commandKeyboard`, `DebugScroller::parseLine`, `DebugScroller::draw`, `DebugScroller::trackCursor`, `DebugScroller::setFile`, `DebugGump::DebugGump`, `DebugGump::~DebugGump`, `DebugGump::getInput`, `DebugGump::message`, `DebugGump::dumpSymbol`, `DebugGump::draw`, `DebugGump::commandKeyboard`, `DebugGump::commandPrivate`, `DebugGump::doMenuCommand`, `DebugGump::buildMenu`, `ViewFile::ViewFile`, `ViewFile::setFile`, `ViewFile::loadFile`, `ViewFile::getLine`
- `source/U8/DEBUGUMP.H`: `ViewFile::getNumLines`, `DebugScroller::getSourceFile`
- `source/U8/FILEBOX.C`: `TextEditGump::getData`, `FileSpec::get`, `FileBox::getDesc`, `NewGumpList::hasType`, `FileBox::FileBox`, `FileBox::setFileSpec`, `FileBox::init`, `FileBox::unInit`, `FileBox::commandPrivate`, `FileBox::setDrive`, `FileBox::setWild`, `DirectoryBox::DirectoryBox`, `DirectoryBox::setDir`, `DirectoryBox::commandMouseLeft`, `FileSelector::FileSelector`, `FileSelector::~FileSelector`, `FileSelector::draw`, `FileSelector::commandPrivate`, `FileSelector::buildResult`
- `source/U8/HANDLES.C`: `howManyFreeHandles`
- `source/U8/LISTBOX.C`: `ListBoxGump::ListBoxGump`, `ListBoxGump::draw`, `ListBoxGump::commandMouseLeft`, `ListBoxGump::commandMouseMovement`, `ListBoxGump::commandNoEvents`, `ListBoxGump::commandPrivate`, `ListBoxGump::setSelected`, `ListBoxGump::setList`, `ListBoxGump::reset`, `ListBoxGump::sort`, `ListBoxGump::getString`
- `source/U8/MISC/CEXIT.C`: `ExitSystem::exit_code`, `Exit`, `Exit`
- `source/U8/MISC/ERROR.C`: `halt`, `halt`, `outOfMemory`, `outOfMemory`, `unableToOpenFile`, `trace`, `traceGet`
- `source/U8/MISC/FERROR.C`: `Fatal`, `Fatal`, `Fatal`
- `source/U8/MISC/FVINFO.C`: `TransformViewport`, `Scale`, `figureDiamond`, `DrawDiamond`, `DrawFilledDiamond`
- `source/U8/PROFILER.C`: `Profiler::Profiler`, `Profiler::interruptHandler`, `Profiler::start`, `Profiler::stop`, `Profiler::process`
- `source/U8/SBUTTON.C`: `GumpShape::get`, `ShapeCycleButton::set_frame`, `ShapeActivatorButton::set_frame`, `ShapeCycleButton::unselect`, `ShapeCycleButton::ShapeCycleButton`, `ShapeCycleButton::draw`, `ShapeCycleButton::select`, `ShapeActivatorButton::ShapeActivatorButton`, `ShapeActivatorButton::draw`, `ShapeActivatorButton::select`, `ShapeActivatorButton::unselect`
- `source/U8/SCROLBAR.C`: `RightActivatorButton::draw`, `LeftActivatorButton::draw`, `UpActivatorButton::draw`, `DownActivatorButton::draw`, `Thumb::Thumb`, `Thumb::setResolution`, `Thumb::draw`, `Thumb::commandMouseMovement`, `Thumb::commandMouseLeft`, `Thumb::setThumb`, `ScrollBar::ScrollBar`, `ScrollBar::commandPrivate`, `ScrollBar::setPos`, `ScrollBar::getPos`, `ScrollBar::setRange`
- `source/U8/SCROLBAR.H`: `Thumb::getThumb`, `Thumb::incThumb`, `Thumb::decThumb`, `DrawMyselfActivatorButton::select`, `DrawMyselfActivatorButton::unselect`, `RightActivatorButton::RightActivatorButton`, `LeftActivatorButton::LeftActivatorButton`, `UpActivatorButton::UpActivatorButton`, `DownActivatorButton::DownActivatorButton`
- `source/U8/SKIPDRAW/WRITSKP.C`: `SkipMaker::SkipMaker`, `SkipMaker::skip_to`, `SkipMaker::segment_can_rle`, `SkipMaker::add_non_rle_run`, `SkipMaker::measure_non_rle_run`, `SkipMaker::add_rle_run`, `SkipMaker::measure_rle_run`, `SkipMaker::optimize`, `EstimateWriteSkip`, `WriteSkip`
- `source/U8/TBUTTON.C`: `TextActivatorButton::TextActivatorButton`, `TextActivatorButton::draw`, `TextActivatorButton::select`, `TextActivatorButton::unselect`, `TextActivatorButton::set_frame`
- `source/U8/TEXTEDIT.C`: `Event::isShift`, `TextEditGump::TextEditGump`, `TextEditGump::~TextEditGump`, `TextEditGump::reset`, `TextEditGump::draw`, `TextEditGump::findLoc`, `TextEditGump::findChar`, `TextEditGump::findScrollPos`, `TextEditGump::commandMouseLeft`, `TextEditGump::commandMouseMovement`, `TextEditGump::commandNoEvents`, `TextEditGump::commandKeyboard`, `TextEditGump::getFocus`, `TextEditGump::loseFocus`
- `source/ZACKCMP/DESKIP.C`: `selectorBase`, `slam`, `waitKey`, `checkKey`, `reconstruct_skipdraw`, `SkipShape::getFrame`, `ZackFile::~ZackFile`, `ZackFile::ZackFile`, `ZackFile::startBuffering`, `ZackFile::stopBuffering`, `ZackFile::dumpIt`, `ZackFile::seek`, `ZackFile::tell`, `ZackFile::bc_read`, `ZackFile::bc_write`, `ZackFile::create`, `decompressShape`, `deskip`

## By file

| File | Functions run | Lines run |
|---|---|---|
| `source/ITEM/BOOK.C` | 9 of 10 (90%) | 151 of 162 (93%) |
| `source/ITEM/COMBIN.C` | 1 of 2 (50%) | 39 of 75 (52%) |
| `source/ITEM/COMBIN.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/ITEM/CONTAIN.C` | 14 of 16 (87%) | 135 of 174 (77%) |
| `source/ITEM/CONTAIN.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/ITEM/EGG.C` | 15 of 16 (93%) | 142 of 169 (84%) |
| `source/ITEM/GLOB.C` | 14 of 16 (87%) | 184 of 205 (89%) |
| `source/ITEM/GRAVE.C` | 14 of 16 (87%) | 126 of 151 (83%) |
| `source/ITEM/GUARDIAN.C` | 1 of 2 (50%) | 9 of 15 (60%) |
| `source/ITEM/ITEM.C` | 136 of 151 (90%) | 1,525 of 1,792 (85%) |
| `source/ITEM/ITEM.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/ITEM/ITEMCACH.C` | 36 of 46 (78%) | 882 of 1,194 (73%) |
| `source/ITEM/ITEMCACH.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/ITEM/ITEMDATA.C` | 3 of 4 (75%) | 38 of 91 (41%) |
| `source/ITEM/ITEMFIND.C` | 17 of 20 (85%) | 285 of 389 (73%) |
| `source/ITEM/ITEMFIND.H` | 4 of 4 (100%) | 4 of 4 (100%) |
| `source/ITEM/MAPFILE.C` | 4 of 5 (80%) | 17 of 22 (77%) |
| `source/ITEM/MONEGG.C` | 6 of 11 (54%) | 56 of 84 (66%) |
| `source/ITEM/NPC.C` | 101 of 125 (80%) | 852 of 1,103 (77%) |
| `source/ITEM/NPC.H` | 40 of 53 (75%) | 40 of 53 (75%) |
| `source/ITEM/PRELOAD.C` | 10 of 11 (90%) | 77 of 82 (93%) |
| `source/ITEM/SCRIT.C` | 2 of 3 (66%) | 32 of 42 (76%) |
| `source/ITEM/TYPE.C` | 5 of 7 (71%) | 23 of 60 (38%) |
| `source/SOUND/DSFXMAN.C` | 44 of 52 (84%) | 636 of 758 (83%) |
| `source/SOUND/DSFXMAN.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/SOUND/SNDMGR.C` | 24 of 28 (85%) | 469 of 582 (80%) |
| `source/SOUND/SONARC.C` | 1 of 2 (50%) | 26 of 36 (72%) |
| `source/U8/AHEADER.C` | 1 of 2 (50%) | 3 of 9 (33%) |
| `source/U8/AHEADER.H` | 2 of 4 (50%) | 2 of 4 (50%) |
| `source/U8/AMUSIC.CPP` | 30 of 39 (76%) | 665 of 935 (71%) |
| `source/U8/ANIM.C` | 9 of 37 (24%) | 264 of 550 (48%) |
| `source/U8/ANIM.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/ANIMCACH.C` | 12 of 14 (85%) | 135 of 159 (84%) |
| `source/U8/ANIMCALL.C` | 11 of 11 (100%) | 414 of 501 (82%) |
| `source/U8/ANIMCLAS.C` | 2 of 2 (100%) | 46 of 57 (80%) |
| `source/U8/ANIMFILE.C` | 1 of 10 (10%) | 9 of 130 (6%) |
| `source/U8/ANIMFILE.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/ANIMPRIM.C` | 15 of 15 (100%) | 670 of 715 (93%) |
| `source/U8/ANODE.C` | 1 of 2 (50%) | 3 of 6 (50%) |
| `source/U8/APPDEBUG.C` | 2 of 4 (50%) | 7 of 42 (16%) |
| `source/U8/ARTLESS.C` | 5 of 7 (71%) | 30 of 41 (73%) |
| `source/U8/ASTREAM.C` | 3 of 4 (75%) | 16 of 23 (69%) |
| `source/U8/ASTREAM.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/AUXFUNCS.C` | 5 of 5 (100%) | 60 of 61 (98%) |
| `source/U8/AUXFUNCS.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/BALLS.C` | 0 of 11 (0%) | 0 of 218 (0%) |
| `source/U8/BARK.C` | 21 of 25 (84%) | 325 of 390 (83%) |
| `source/U8/BARK.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/BARKFIDG.C` | 4 of 4 (100%) | 49 of 49 (100%) |
| `source/U8/BASECAM.C` | 2 of 7 (28%) | 38 of 66 (57%) |
| `source/U8/BUTTON.C` | 7 of 12 (58%) | 62 of 104 (59%) |
| `source/U8/CAFONT.C` | 10 of 11 (90%) | 51 of 60 (85%) |
| `source/U8/CAMERA.C` | 35 of 42 (83%) | 718 of 1,028 (69%) |
| `source/U8/chargen.c` | 2 of 5 (40%) | 13 of 76 (17%) |
| `source/U8/COLBUF.C` | 4 of 8 (50%) | 44 of 97 (45%) |
| `source/U8/COLBUF.H` | 5 of 5 (100%) | 5 of 5 (100%) |
| `source/U8/COMBATBR.C` | 18 of 20 (90%) | 282 of 307 (91%) |
| `source/U8/COMBOBOX.C` | 1 of 6 (16%) | 1 of 79 (1%) |
| `source/U8/CONTGUMP.C` | 23 of 27 (85%) | 488 of 631 (77%) |
| `source/U8/CONTRECT.C` | 1 of 1 (100%) | 3 of 3 (100%) |
| `source/U8/CONTRECT.H` | 2 of 2 (100%) | 2 of 2 (100%) |
| `source/U8/DEBUGGER.C` | 0 of 14 (0%) | 0 of 124 (0%) |
| `source/U8/DEBUGGER.H` | 0 of 1 (0%) | 0 of 1 (0%) |
| `source/U8/DEBUGUMP.C` | 2 of 27 (7%) | 3 of 658 (0%) |
| `source/U8/DEBUGUMP.H` | 0 of 2 (0%) | 0 of 2 (0%) |
| `source/U8/DISPATCH.C` | 40 of 49 (81%) | 350 of 513 (68%) |
| `source/U8/DIST.C` | 3 of 3 (100%) | 40 of 40 (100%) |
| `source/U8/DLIST.C` | 33 of 38 (86%) | 643 of 714 (90%) |
| `source/U8/DLIST.H` | 13 of 20 (65%) | 21 of 29 (72%) |
| `source/U8/DLITEM.C` | 15 of 16 (93%) | 357 of 422 (84%) |
| `source/U8/DLITEM.H` | 4 of 4 (100%) | 6 of 6 (100%) |
| `source/U8/DRAGGUMP.C` | 6 of 6 (100%) | 85 of 89 (95%) |
| `source/U8/DRAGGUMP.H` | 0 of 1 (0%) | 0 of 1 (0%) |
| `source/U8/EDITEM.C` | 8 of 12 (66%) | 196 of 303 (64%) |
| `source/U8/EVENT/CMEVENT.C` | 10 of 16 (62%) | 46 of 107 (42%) |
| `source/U8/EVENT/CMPOINT.C` | 3 of 3 (100%) | 16 of 18 (88%) |
| `source/U8/EVENT/CMSELECT.C` | 7 of 10 (70%) | 103 of 128 (80%) |
| `source/U8/EVENT/CTMPOINT.C` | 13 of 15 (86%) | 79 of 104 (75%) |
| `source/U8/EVENT/CTRACKER.C` | 2 of 5 (40%) | 7 of 30 (23%) |
| `source/U8/FANIM.C` | 2 of 2 (100%) | 6 of 6 (100%) |
| `source/U8/FILE/CFILE.C` | 15 of 30 (50%) | 143 of 381 (37%) |
| `source/U8/FILE/CSHRFILE.C` | 3 of 10 (30%) | 9 of 88 (10%) |
| `source/U8/FILE/FEXIST.C` | 1 of 1 (100%) | 4 of 4 (100%) |
| `source/U8/FILE/FILESPEC.C` | 9 of 13 (69%) | 160 of 224 (71%) |
| `source/U8/FILEBOX.C` | 0 of 19 (0%) | 0 of 290 (0%) |
| `source/U8/FLAG.C` | 4 of 6 (66%) | 36 of 83 (43%) |
| `source/U8/FLEX/FASTFLEX.C` | 5 of 7 (71%) | 26 of 35 (74%) |
| `source/U8/FLEX/FLEX.C` | 16 of 21 (76%) | 137 of 183 (74%) |
| `source/U8/FLEX/SPCHFLEX.C` | 5 of 5 (100%) | 102 of 103 (99%) |
| `source/U8/FLEX/STEPFLEX.C` | 14 of 16 (87%) | 91 of 118 (77%) |
| `source/U8/FLICPLAY.C` | 12 of 12 (100%) | 262 of 358 (73%) |
| `source/U8/FONT.C` | 15 of 20 (75%) | 113 of 165 (68%) |
| `source/U8/FORMAT.C` | 1 of 1 (100%) | 162 of 181 (89%) |
| `source/U8/GAMETIME.C` | 13 of 17 (76%) | 93 of 106 (87%) |
| `source/U8/GAMETIME.H` | 4 of 4 (100%) | 4 of 4 (100%) |
| `source/U8/GRANTPEA.C` | 3 of 4 (75%) | 75 of 110 (68%) |
| `source/U8/GRAPHICS/CCURRVP.C` | 2 of 2 (100%) | 7 of 7 (100%) |
| `source/U8/GRAPHICS/CGLOBVP.C` | 1 of 1 (100%) | 8 of 8 (100%) |
| `source/U8/GRAPHICS/CGLOBVP.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/GRAPHICS/CICRTC.C` | 1 of 1 (100%) | 6 of 6 (100%) |
| `source/U8/GRAPHICS/CPALETTE.C` | 10 of 16 (62%) | 102 of 151 (67%) |
| `source/U8/GRAPHICS/CPALETTE.H` | 0 of 1 (0%) | 0 of 1 (0%) |
| `source/U8/GRAPHICS/CRECT.C` | 6 of 7 (85%) | 32 of 35 (91%) |
| `source/U8/GRAPHICS/CSHAPE.C` | 19 of 34 (55%) | 78 of 150 (52%) |
| `source/U8/GRAPHICS/CVPORT.C` | 10 of 14 (71%) | 67 of 126 (53%) |
| `source/U8/GRAPHICS/CYTABLE.C` | 1 of 2 (50%) | 12 of 26 (46%) |
| `source/U8/GRAPHICS/CYTABLE.H` | 1 of 2 (50%) | 1 of 7 (14%) |
| `source/U8/GRAPHICS/INITSYS.C` | 3 of 3 (100%) | 11 of 14 (78%) |
| `source/U8/GRAPHICS/MERGEARY.C` | 1 of 1 (100%) | 41 of 49 (83%) |
| `source/U8/GRAVITY.C` | 13 of 13 (100%) | 480 of 516 (93%) |
| `source/U8/GRAVITY.H` | 10 of 11 (90%) | 10 of 11 (90%) |
| `source/U8/HANDLES.C` | 0 of 1 (0%) | 0 of 16 (0%) |
| `source/U8/INIT.C` | 13 of 18 (72%) | 278 of 349 (79%) |
| `source/U8/INIT.H` | 1 of 1 (100%) | 8 of 8 (100%) |
| `source/U8/INTER.C` | 10 of 12 (83%) | 701 of 872 (80%) |
| `source/U8/INTER.H` | 19 of 19 (100%) | 19 of 19 (100%) |
| `source/U8/INTLIST.C` | 1 of 1 (100%) | 14 of 18 (77%) |
| `source/U8/IRGUMP.C` | 11 of 15 (73%) | 174 of 223 (78%) |
| `source/U8/KERNEL.C` | 63 of 71 (88%) | 1,045 of 1,250 (83%) |
| `source/U8/KTEXTED.C` | 8 of 20 (40%) | 66 of 238 (27%) |
| `source/U8/LISTBOX.C` | 1 of 12 (8%) | 1 of 145 (0%) |
| `source/U8/LOITER.C` | 3 of 3 (100%) | 68 of 68 (100%) |
| `source/U8/MAIN.C` | 4 of 8 (50%) | 43 of 134 (32%) |
| `source/U8/MAIN.H` | 0 of 1 (0%) | 0 of 1 (0%) |
| `source/U8/MAINMENU.C` | 14 of 15 (93%) | 433 of 563 (76%) |
| `source/U8/MEM/CMEMHNDP.C` | 2 of 5 (40%) | 13 of 43 (30%) |
| `source/U8/MENU.C` | 9 of 36 (25%) | 146 of 409 (35%) |
| `source/U8/MESSAGE.C` | 4 of 4 (100%) | 49 of 50 (98%) |
| `source/U8/MISC/CBIOS.C` | 0 of 7 (0%) | 0 of 87 (0%) |
| `source/U8/MISC/CDLIST.C` | 9 of 15 (60%) | 68 of 127 (53%) |
| `source/U8/MISC/CEXIT.C` | 1 of 4 (25%) | 5 of 20 (25%) |
| `source/U8/MISC/CLLIST.C` | 6 of 9 (66%) | 47 of 88 (53%) |
| `source/U8/MISC/ERROR.C` | 2 of 9 (22%) | 11 of 76 (14%) |
| `source/U8/MISC/FERROR.C` | 0 of 3 (0%) | 0 of 31 (0%) |
| `source/U8/MISC/FVINFO.C` | 5 of 10 (50%) | 19 of 104 (18%) |
| `source/U8/MISSILE.C` | 3 of 3 (100%) | 48 of 53 (90%) |
| `source/U8/MLIST.C` | 13 of 15 (86%) | 154 of 205 (75%) |
| `source/U8/MONDATA.C` | 1 of 2 (50%) | 7 of 14 (50%) |
| `source/U8/MOTRAK.C` | 13 of 13 (100%) | 294 of 321 (91%) |
| `source/U8/MOTRAK.H` | 2 of 2 (100%) | 6 of 6 (100%) |
| `source/U8/MSGPROC.C` | 2 of 2 (100%) | 113 of 122 (92%) |
| `source/U8/MUSICFLS.CPP` | 11 of 12 (91%) | 236 of 439 (53%) |
| `source/U8/MVSCN/MVSCRN.C` | 1 of 1 (100%) | 34 of 35 (97%) |
| `source/U8/NEWGUMP.C` | 44 of 49 (89%) | 352 of 420 (83%) |
| `source/U8/NOTLIST.C` | 1 of 1 (100%) | 47 of 51 (92%) |
| `source/U8/OCCLUDE.C` | 8 of 9 (88%) | 120 of 130 (92%) |
| `source/U8/PAGAN.C` | 14 of 15 (93%) | 170 of 191 (89%) |
| `source/U8/PAL.C` | 25 of 31 (80%) | 268 of 357 (75%) |
| `source/U8/PAL.H` | 2 of 2 (100%) | 2 of 2 (100%) |
| `source/U8/PATHFIND.C` | 7 of 9 (77%) | 238 of 287 (82%) |
| `source/U8/PREAMBLE.C` | 7 of 8 (87%) | 83 of 88 (94%) |
| `source/U8/PREAMBLE.H` | 2 of 2 (100%) | 2 of 2 (100%) |
| `source/U8/PRIORITY.C` | 2 of 2 (100%) | 17 of 20 (85%) |
| `source/U8/PRIORITY.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/PRISM.C` | 3 of 3 (100%) | 26 of 27 (96%) |
| `source/U8/PROCESS.C` | 38 of 53 (71%) | 367 of 498 (73%) |
| `source/U8/PROCMON.C` | 1 of 5 (20%) | 10 of 46 (21%) |
| `source/U8/PROFILER.C` | 0 of 5 (0%) | 0 of 37 (0%) |
| `source/U8/REFSTORE.C` | 8 of 8 (100%) | 81 of 85 (95%) |
| `source/U8/REFSTORE.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/RPDUMP.C` | 9 of 9 (100%) | 93 of 96 (96%) |
| `source/U8/SAVEGAME.C` | 4 of 4 (100%) | 92 of 106 (86%) |
| `source/U8/SBUTTON.C` | 6 of 17 (35%) | 15 of 43 (34%) |
| `source/U8/SBUTTON.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/SCRATCHM.C` | 6 of 7 (85%) | 49 of 51 (96%) |
| `source/U8/SCRATCHM.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/SCROLBAR.C` | 0 of 15 (0%) | 0 of 234 (0%) |
| `source/U8/SCROLBAR.H` | 1 of 10 (10%) | 1 of 10 (10%) |
| `source/U8/SKIPDRAW/FWRITSKP.C` | 3 of 3 (100%) | 54 of 61 (88%) |
| `source/U8/SKIPDRAW/IWRITSKP.C` | 8 of 8 (100%) | 113 of 143 (79%) |
| `source/U8/SKIPDRAW/WRITSKP.C` | 0 of 10 (0%) | 0 of 325 (0%) |
| `source/U8/SLIDER.C` | 5 of 5 (100%) | 43 of 45 (95%) |
| `source/U8/SLIDER.H` | 0 of 1 (0%) | 0 of 1 (0%) |
| `source/U8/SPRITE.C` | 4 of 4 (100%) | 69 of 94 (73%) |
| `source/U8/SSQUARE.C` | 1 of 1 (100%) | 2 of 2 (100%) |
| `source/U8/STATGUMP.C` | 0 of 6 (0%) | 0 of 79 (0%) |
| `source/U8/STATREST.C` | 6 of 9 (66%) | 64 of 76 (84%) |
| `source/U8/STDINT.C` | 5 of 5 (100%) | 26 of 53 (49%) |
| `source/U8/STDINT.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/SYSTEM/LSYSTEM.C` | 11 of 12 (91%) | 54 of 57 (94%) |
| `source/U8/SYSTEM/SYSTEM.C` | 0 of 1 (0%) | 0 of 3 (0%) |
| `source/U8/SYSTIMER.C` | 4 of 6 (66%) | 25 of 34 (73%) |
| `source/U8/TARGGUMP.C` | 4 of 7 (57%) | 30 of 61 (49%) |
| `source/U8/TBUTTON.C` | 5 of 10 (50%) | 31 of 62 (50%) |
| `source/U8/TEXT/CWRKSTR.C` | 3 of 10 (30%) | 17 of 114 (14%) |
| `source/U8/TEXTEDIT.C` | 0 of 14 (0%) | 0 of 265 (0%) |
| `source/U8/TEXTGUMP.C` | 23 of 35 (65%) | 247 of 358 (68%) |
| `source/U8/TEXTGUMP.H` | 2 of 4 (50%) | 2 of 4 (50%) |
| `source/U8/U8DIR.C` | 1 of 1 (100%) | 7 of 8 (87%) |
| `source/U8/U8DISPAT.C` | 8 of 11 (72%) | 45 of 71 (63%) |
| `source/U8/U8GMPSHP.C` | 4 of 4 (100%) | 27 of 29 (93%) |
| `source/U8/U8POINT.C` | 9 of 9 (100%) | 111 of 115 (96%) |
| `source/U8/U8SBAR.C` | 11 of 13 (84%) | 98 of 126 (77%) |
| `source/U8/U8SBAR.H` | 3 of 5 (60%) | 3 of 5 (60%) |
| `source/U8/U8YESNO.C` | 4 of 4 (100%) | 37 of 42 (88%) |
| `source/U8/U8YESNO.H` | 0 of 1 (0%) | 0 of 1 (0%) |
| `source/U8/UPROCESS.C` | 13 of 20 (65%) | 212 of 373 (56%) |
| `source/U8/URANDOM.C` | 3 of 4 (75%) | 10 of 14 (71%) |
| `source/U8/WAIT.C` | 7 of 15 (46%) | 56 of 118 (47%) |
| `source/U8/WAIT.H` | 3 of 5 (60%) | 3 of 5 (60%) |
| `source/U8/WORLD.C` | 27 of 43 (62%) | 988 of 1,796 (55%) |
| `source/U8/WORLD.H` | 1 of 1 (100%) | 1 of 1 (100%) |
| `source/U8/WPNCACHE.C` | 12 of 15 (80%) | 76 of 104 (73%) |
| `source/U8/YAMM.C` | 21 of 33 (63%) | 249 of 345 (72%) |
| `source/U8/YAMM.H` | 2 of 2 (100%) | 2 of 2 (100%) |
| `source/U8/ZSEARCH.C` | 0 of 3 (0%) | 0 of 60 (0%) |
| `source/UNK/UNITFILE.C` | 2 of 3 (66%) | 14 of 29 (48%) |
| `source/XCACHE/CACHE.C` | 19 of 31 (61%) | 341 of 664 (51%) |
| `source/XCACHE/CACHE.H` | 4 of 4 (100%) | 4 of 4 (100%) |
| `source/XCACHE/FLEXHAND.C` | 2 of 3 (66%) | 23 of 28 (82%) |
| `source/XCACHE/HANDLER.C` | 4 of 4 (100%) | 20 of 23 (86%) |
| `source/XCACHE/SHAPHAND.C` | 14 of 18 (77%) | 131 of 214 (61%) |
| `source/ZACKCMP/DESKIP.C` | 16 of 34 (47%) | 18 of 409 (4%) |
