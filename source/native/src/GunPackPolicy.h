#pragma once
#include "GunTableLoader.h"
#include "ChamberPolicy.h"
#include "ModPolicy.h"
#include "ShotgunPolicy.h"
#include "ShotgunCatalog.h"   // the base gun's shotgun table
#include "PartKitPolicy.h"   // core slot kits
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// P1: gun packs - add-on mods that add Haze guns without a DLL of their own.
// A pack ships Data/SKSE/Plugins/HazeArsenal/Guns/<pack>.txt (format haze-gun-pack/v1, '|' fields like HazeGunTable.txt):
//   PACK|haze-gun-pack/v1|<pack name>                        first record of the file
//   GUN|<plugin>|<0xlocal>|<0xbase>|<perkClass>|<ammo>|<mode>|<capacity>|<rate>|<semiInterval>|<name>
//   TIME|<plugin>|<0xlocal>|<posture>|<length>|<sound>|<attach>   posture as in HazeGunTable.txt (reloadThird, ...)
//        a pack gun measures first-person clips with reloadFirst / cycleFirst when given (else the third-person time);
//        afterloadFirst / afterloadThird / afterloadThirdSneak = the PHASE afterload close of that view (else the cycle time).
//   SHOP|<plugin>|<0xlocal>|<price>|<tier 1-3>|<gift 0/1>          P2: sold by the Haze merchant from that tier, Haze_Tier
//        keyword, gift = intro gift candidate (tier 1 only). Without SHOP the gun is not sold and keeps its own value.
//   MODS|<plugin>|<0xlocal>|base                                   P2: takes the base gun's parts and tier upgrades - only
//        for a model whose attachment points match the base gun's (same tier as the base). Without MODS: not modifiable.
//   VISUAL|<plugin>|<0xlocal>|base                                 P2: the base gun's magazine drop / hand magazine - only for
//        the base gun's magazine meshes and clips with its HazeMagVisual events (else the reload sound stays the common one).
// P3 (the 0.99.9 / effect tables, each optional; a gun without them keeps P1/P2 behaviour):
//   CHAMBER|<plugin>|<0xlocal>|<closed|open>|<none|handle|slide|bolt|shotgun>   closed = one round stays in the chamber;
//        handle / slide = tactical reload (insert only) when a round is chambered, charge after an empty one (needs both
//        CLIP lines and the pack's own Tactical / Charge OAR sets); bolt = bolt action (CLIP tactical: insert-only clip);
//        shotgun = charging handle before the first shot after an empty tube (needs CLIP charge).
//        open|handle (or slide) = an open-bolt gun with the split - rounds left: tactical (insert only, the bolt is back),
//        empty: the full reload; no round stays in the chamber. open|none = the old open-bolt rule (always the full reload).
//   CLIP|<plugin>|<0xlocal>|<tactical|charge>|<1P stand>|<1P sneak>|<3P stand>|<3P sneak>   clip lengths (s)
//   DRAWSETTLE|<plugin>|<0xlocal>|<timeout 0.5-5 s>   after a draw, ADS of this gun waits
//        for the annotation HazeDrawSettled at the end of its draw (equip) clips; the timeout only covers a missing marker
//   CLIP|<plugin>|<0xlocal>|<insert_empty|insert_tactical>|<4 lengths>   the magazine of
//        this gun is already out (an earlier reload was cancelled after HazeMagVisualOut, same session / weapon / instance):
//        the reload plays the insert-only clip - reload phase 5 (insert_empty: no round chambered, the clip still ends with
//        the charge) or 6 (insert_tactical: a round chambered) - instead of the full clip. Kind, HazeMagVisualIn /
//        HazeChargeDone proofs, the owed charge after a cancel, rounds and stock are those of the full reload of that kind.
//        Without the line the full clip plays as before.
//   MUZZLE|<plugin>|<0xlocal>|<x>|<y>|<z>        barrel exit in the gun's WNAM model frame (muzzle flash / smoke)
//   FALLOFF|<plugin>|<0xlocal>|<start ft>|<end ft>|<minimum 0-1>   distance damage falloff (else the base gun's)
//   MAGAZINE|<plugin>|<0xlocal>|<donor nif>|<drop piece>|<cx>|<cy>|<cz>|<lx>|<ly>|<lz>|<tx>|<ty>|<tz>|<half long>|<half mid>|<half thin>
//   MAGPIECE|<plugin>|<0xlocal>|<shape>|<vertices>|<triangles>|<body>|<mag>   (1-8 after MAGAZINE) the gun's own magazine visual
//        (P4 builder writes them from the model like project/magazine_drop); takes precedence over VISUAL|base.
//   SHOTDROP|<plugin>|<0xlocal>|<1p|3p>|<part clip id>|<s>   (R2): when that part clip of the
//        view passes <s> seconds (once per start), the MAGDROP nodes fall like a reload out (same display settings, no
//        reload needed: an en-bloc clip pinged out on the last shot). GUN or REPLACE above, 0-30 s; once per clip,
//        at most 4 clips per view (hip / sighted last-shot clips).
//   MAGDROP|<plugin>|<0xlocal>|<node>|<cx>|<cy>|<cz>|<lx>|<ly>|<lz>|<tx>|<ty>|<tz>|<half long>|<half mid>|<half thin>   a gun whose clips own the magazine (part_motion magazine tracks). At the accepted HazeMagVisualOut a copy
//        of each shown named node (look clones first, then the base model) falls to the ground; box = the first shown node's
//        (its local frame, as MAGAZINE). From that out until the magazine is back (In / a completed reload / kept out after a
//        cancel) the nodes are culled in both views. a HazeMagVisualHand[N] marker of the reload (the hand takes
//        the new magazine) shows them again for the rest of that reload (a cancel hides them again until In). At most 8 per gun, once per node; ignored on a gun the clips do not own.
//   MAGTHROW|<plugin>|<0xlocal>|<node>   after the MAGDROP line of that node, at most 4 per
//        gun. The node does not fall at the reload out (nor SHOTDROP) and the out does not cull it; when a part clip of the
//        shown view culls it (shown -> culled) after it moved more than 5 (gun frame) from its pose at the clip start, the
//        MAGDROP copy leaves from its last shown world pose with the speed / turn rate of its last two shown frames.
//   MAGTHROWV|<plugin>|<0xlocal>|<node>|<clip id>|<vx>|<vy>|<vz>|<spin>   after the MAGTHROW line of that
//        node, once per clip id, at most 8 per node. A throw while that part clip plays leaves with this velocity (gun frame,
//        units / s, -3000..3000 each, turned by the gun root's world rotation) and spin rate (rad / s, 0..40) instead of the
//        motion of its last two shown frames (the spin axis stays that motion's, else the copy's default).
//   MODANCHOR|...|<look list>|<look id>|hide|<name>[,<name>...]   while the look is shown, those
//        nodes / shapes are culled (any position's, e.g. a belt under a STANAG look). 1-32 names, once per look.
//   MAGHAND|<plugin>|<0xlocal>|<1-99>|<tx>|<ty>|<tz>|<qx>|<qy>|<qz>|<qw>   the seat pose N
//        (Weapon bone relative to the support hand at the seating frame) of this gun's hand magazine, used by its clips'
//        marker HazeMagVisualHand<N> (N 1-99); without it marker N keeps the earlier behaviour. At most 32 per gun.
//   MODANCHOR|...|<look list>|<look id>|maghand|<1-99>|<dx>|<dy>|<dz>   while the look is installed, seat N moves by this
//        support-hand-space offset (installed looks add up; |d| <= 50). Position only - the orientation follows the well.
// P5a-2: FO4-style extended modification - positions per gun group, a kit per position, looks to choose.
//   MODSTYLE|<plugin>|<0xlocal>|fo4|<group>                       the gun uses the extended window with the group's positions
//   MODSLOT|<group>|<position id>|<name>|<look list>|<kit plugin>|<0xkit local>|<hide names>   one position (several positions
//        may share a look list: several parts on one body part); installing a look there uses one kit item and hides the
//        base model's nodes / shapes named in <hide names> (comma list, may be empty) (P5b). The kit is an item of the gun's
//        own plugin (a REPLACE: its resource), a core slot kit, or an item of the plugin of any GUN line / the
//        resource of any REPLACE line in the files read with the same PACK name (one shared kit for a pack of two ESPs).
//   MODANCHOR|<plugin>|<0xlocal>|<look list>|<look id>|muzzle|<x>|<y>|<z>   P5b: the look's muzzle point (gun model frame)
//   MODANCHOR|...|<look list>|<look id>|laserbeam|<beam shape>|<sx,sy,sz>|<ax,ay,az>|<length>|<dot shape|->   the beam of a laser look reaches the camera aim point - turned about its start (x,y,z in
//        the shape's own frame) from its axis to the aim point and stretched from <length> (own units) to the distance; the
//        dot shape (or -) moves to the hit in third person. After the look's laser line, a shape it lists, once, at most 4.
//   MODANCHOR|...|<look list>|<look id>|laser|<beam shapes,>|<hide shapes,|->   (user A1/A2/A7):
//        a laser look. Laser on: the beam shapes show and the screen centre gets a red dot (also while aiming); off: the beams
//        hide. The hide shapes (the fixed-distance end dot) always hide. A look of kind "laser" counts its effects only while
//        the laser is on (the first such look only); on another kind (suppressor, sight ...) its effects always count
//.
//        Optional 9th field <r,g,b> (0..1 each): the dot's colour = the beam's; without it red.
//        1-16 beam names, 0-16 hide names (64 chars each), once per look.
//   MODANCHOR|...|<look list>|<look id>|flashglow|<shape,..>|<r,g,b|->|<multiplier|->   while this
//        look's flashlight is on, its 1-16 shapes glow (lighting shader emissive colour 0..1 each, - = the shape's own unless black,
//        else white; multiplier 0.1-200, - = 50 like the core HK416 lens; Own_Emit on). Off = the shapes' own values. A lens that
//        is part of a larger mesh needs a glow map in the NIF. Once per look; without a flashlight on the look it does nothing.
//   MODANCHOR|...|<look list>|<look id>|flashtube|<nif>|<depth 0-100>   after the flashlight line - the
//        NIF (open end at its origin, body along -X) hangs under the light, +X on the light axis, <depth> in front of it.
//   MODANCHOR|...|<look list>|<look id>|flashlight|<lens x,y,z>|<direction x,y,z>|<LIGH plugin>|<0xLIGH>   a
//        flashlight look. On (default off): the LIGH (a shadow spot light in the pack plugin) is generated at the lens point
//        (gun model frame, |v| <= 500), pointing along the direction (normalised, length >= 0.5). Once per look.
//   MODVALUE / MODKIND ...|muzzle_flash|pct|<-100..>   the muzzle flash size while the look is installed
//        (-80 = x0.2, e.g. a flash hider / suppressor; -100 = no flash; effects of several looks add up).
//   MODVALUE / MODKIND ...|selector|set|<mode>[,<mode>[,<mode>]]   the selector's modes of a receiver look (auto,
//        semi, pump; listed order = selector order after safe; pump only on a shotgun). Without it: the BASE selector,
//        else safe + the gun's own mode.
//   MODANCHOR|...|<look list>|<look id>|sightline|<rear x,y,z>|<front x,y,z>   the real sight
//        line of a sight look (gun model frame; iron: rear aperture -> front post tip, optic: lens centre -> reticle);
//        |front - rear| >= 1 and at most 10 deg from +Y, once per look. While installed, the first-person aim lock puts
//        this line (not the barrel +Y) on the camera ray; a MODGLOBAL position's look wins over another position's.
//   MODANCHOR|...|<look list>|<look id>|altsight|<rear x,y,z>|<front x,y,z>|<zoom>|<oar|->|<eyedistance|->   the look's second sight (a dot on top of a scope). The Y menu "조준 전환" card switches the held
//        instance between the look's own sight and this one (from the next ADS). Then: this sight line (same rules as
//        sightline), zoom 1-20 exactly (+ perk zoom), the OAR value of the MODGLOBAL position (- = the look's own), the eye
//        distance 3-40 (- = the MCM one) and no scope overlay. The look's effects never change. Once per look.
//   MODDEFAULT|<plugin>|<0xlocal>|<position>|<look id|->|<display name>   the position's
//        default option = the base model state there, stored as "nothing installed" (no [Mod N], MODGLOBAL 0, SIGHTLINE,
//        the base magazine). (FB): a real <look id> gives its effects (MODKIND + MODVALUE,
//        as installed) while the position is in the default state - also on an unmodified gun (effectLooks). <look id> = the MODLOOK of the position's list that is the base model (choosing it
//        returns to the default), "-" = a virtual default entry (empty / original finish). The default cannot be removed;
//        double click on an installed look = back to the default. Once per position, MODSTYLE above.
//   MODSTATEDEFAULT|<plugin>|<0xlocal>|<look list>|<look id>|<open|folded>   the state a
//        look with MODANCHOR fold (above) starts in; once per look, no line = open. A gun whose fold card was never used shows it,
//        with its MODSTATEVALUE effects. The first fold look of a kind (position order; installed, else MODDEFAULT) decides.
//        A look change that changes the default of a kind puts that kind to the new default; else the state is kept.
//   MODCOST|<plugin>|<0xlocal>|<position>|<free|kit>   free: no kit is used or returned by any change of that position
//   MODALLOW|<plugin>|<0xlocal>|<child position>|<parent position>|<parent look id|->|<child look ids,|*|->   G07-RAIL-01
// while the parent position holds that look (- = its default) the child position
//        offers only those looks (* all, - none: only the child's default). A parent state without a line: no limit. Refused
//        in the UI and the native path; a change of the parent that would leave an installed child outside the set is refused.
//   MODVARIANT|<plugin>|<0xlocal>|<child position>|<child look id|->|<parent position>|<parent look id|->|<display look id|->
//        what the child shows for (child state, parent state): that look's model / hides / sight line / OAR value / laser /
//        flashlight (- = the base model there). Effects, kits, [Mod N] and saves stay with the installed child look.
//        No cycles; unknown positions / looks drop the line at the end of the file.
//        a child may have lines for several parent positions - a look is allowed when any of them allows
//        it (a parent state without a line: no limit); the first parent (order of its first line) with a matching MODVARIANT
//        decides what shows.
//   MODGUNNAME|<plugin>|<0xlocal>|<look list>|<look id>|<name>   while the
//        look is installed the gun name part of the item name is <name> (1-64 characters, no control characters): the
//        prefix "Haze* " / "Haze ", the tier "(T<n>)", "[Mod N]" and the class tag stay. MODLOOK above, once per look; with
//        several, the first position (group order) with an installed named look wins.
//   MODPARTCLIP|<plugin>|<0xlocal>|<look list>|<look id>|<1p|3p>|<clip id>|<replacement clip id>   while the look is installed, that view starts <replacement clip id> wherever the
//        part motion would start <clip id> (shot triggers and their body layers, graph-event clips, BOLTLAST last clips,
//        BOLTHOLD / BOLTCOCK hold clips). A replacement the gun's motion data lacks, or one that binds no node, falls back to
//        the original clip. MODLOOK above; per look and view a clip once (32 lines a look); several looks replacing one clip:
//        the first position (group order) with an installed look wins (as MODGUNNAME). Ids are compared lower case.
//   MODBLOCK|<plugin>|<0xlocal>|<look list>|<look id>|<blocked position>   while the
//        look is installed that position stays empty (an integral suppressor blocks the muzzle). Installing the look takes off what
//        is there (its kit back when paid); the blocked position refuses looks and is shown greyed; its base parts are hidden
//        (a MODDEFAULT there counts as not installed). Up to 16 per look; a position of the look's own list is dropped.
//   MODTIME|<plugin>|<0xlocal>|<look list>|<look id>|<reloadFirst|tactical|charge|insert_empty|insert_tactical|cycle>[Third|ThirdSneak]|<length>|<sound>|<attach>
//        (magazine variant clips): while the look is installed the FIRST-PERSON
//        time of that clip is this one. <clip>Third (reloadThird, tacticalThird, chargeThird, insert_emptyThird,
//        insert_tacticalThird, cycleThird) = the THIRD-PERSON time, <clip>ThirdSneak = third person sneaking (else <clip>Third);
//        without them third person keeps the gun's. length 0.1-30 s, sound / attach 0-length; once per look and clip. reloadFirst = the full (empty / normal) magazine reload; tactical / charge = CLIP sets; insert_* =
//        the insert-only clips; cycle = the lever / bolt cycle after a shot (phase 2; not the pump stroke,
//        the charge cycle or the PHASE afterload close). A look flag charge_in_reload (MODVALUE ...|charge_in_reload|flag|1): its empty reload clip
//        charges the gun itself - the empty reload counts as charged once the magazine is seated (no extra Charge).
//        (v12): a look flag charge_after_reload (MODVALUE ...|charge_after_reload|flag|1): an empty magazine reload
//        owes the handle - the Charge set (0x802 = 2) plays next in both views; the bolt stays open (BOLTHOLD) until then.
//        a look flag fo4_magazine_motion (MODVALUE ...|fo4_magazine_motion|flag|1): in first person the
//        part clips drive the magazine nodes of the weapon / look NIF (v channels too) and the Haze magazine display (out /
//        drop / hand / in / kept-out) does not run; rounds, states, markers, Charge and cancel stay. Third person unchanged.
//        MAGHAND seats: 1-99, all may be used (magazine variants: base 1-24, variant v = 24 v + base, recommended).
//   MODCOST|<plugin>|<0xlocal>|<position>|look|<look id>|<free|kit>   one look of the
//        position's list is free (no kit to put it on or take it off). A kit is held only while a paid look is installed:
//        default -> paid -1, paid -> default +1, paid -> paid 0, paid -> free +1, free -> paid -1, free <-> default 0.
//        Once per look; a look outside the position's list or an unknown position drops the line.
//        (kit = the default rule: one kit per installed look, returned when it goes back to the default). Once per position.
//   DRAWCYCLE|<plugin>|<0xlocal>|<1p|3p|both>   the gun's draw clip in that view works the
//        handle / slide / bolt - once fully drawn with rounds in it, the owed cycle / charge is done (a round chambered, a
//        BOLTHOLD bolt closes). GUN or REPLACE above, once. An empty gun is unchanged.
//   SHOTMOTION|<plugin>|<0xlocal>|1   an owned AR / SMG press ([AutoPressOwned]) of this gun
//        plays the attack release clip on the first shot of a burst although [AutoPressOwned] bShotMotion is 0
//        (the default). GUN or REPLACE above, once.
//   SPINUP|<plugin>|<0xlocal>|<up s>|<down s>[|<glob plugin>|<0xglob local>]   (user
// ): the barrel spins up before the first shot (player only, not saved). GUN or REPLACE above, once; up
//        0.05-10 s, down 0-10 s. A look / part `spinup|set|<s>` sets the instance spin-up (0 = none). Optional GLOB (own
//        plugin; a REPLACE: its resource): 0 idle, 1 spinning up, 2 spun (firing allowed), 3 spinning down - for the
//        pack's OAR sets. Part clips spinup / spinloop (end loop) / spindown of the PartMotion file follow the phase.
//   BELT|<plugin>|<0xlocal>|<looks>|<node 1>|...|<node N>   an ammunition belt that shortens
//        with the rounds left (GUN or REPLACE above, once; N 1-32 unique node names, the next round first). looks: `*` or a
//        comma list of <look list>/<look id> (`<list>/-` = nothing installed at a position of that list); another
//        installed look = the rule is off. Player gun, both views: rounds left k (a chambered round not counted) -> nodes
//        1..min(k, N) shown, the rest hidden; a playing part clip that drives a node wins for that node.
//   PHASE|<plugin>|<0xlocal>|afterload|<20-99>[|always]   the action owed right after a FEED tube load
//        (an empty-tube start, or a lever still owed) uses this reload phase instead of the cycle phase 2. (v14 A2,
// ): "always" owes it after every tube load that inserted at least one round (a top-up closes the bolt
//        too); it ends like a cycle (needsCycle cleared, a pending casing only if there is one).
//   PHASE|<plugin>|<0xlocal>|clipload|<20-99>|<N>   (Mosin request): a FEED tube gun whose reload starts
//        with capacity - loaded >= N and >= N rounds to insert uses this reload phase (0x802) instead of 3 (its clip /
//        stripper load). The clip's HazeFeedInsert_<FP|TP>_1..N / HazeFeedEnd_<FP|TP>_1..N prove the rounds like any tube
//        clip; cancel, the owed action (PHASE afterload) and clip-out end as before. Once per gun; needs FEED tube or a shell-loading shotgun (its SHOTGUN line, else the base / replaced core gun's table is ShellByShell: the
//        shell reload starts in this phase when it fits, the shell proofs are unchanged); must differ from afterload.
//        Policy: hazePack::clipLoadStart.
//   BASE|<plugin>|<0xlocal>|<field>|<value>   (request): the gun's own base value (GUN or
//        REPLACE above, each field once). Fields (baseFields, one table): capacity (1-500), mode (automatic | semi | bolt |
//        lever), rate (0.001-20: the fire interval is 60 / (600 RPM x rate) unless the mode is semi and semiInterval > 0),
//        semiInterval (0-10 s, semi only; 0 = use rate), name (v14 A7: 1-100 characters, the row name the HUD
//        shows - "Haze* <name> (T<n>)"; gameplay values unchanged), selector (<mode>[,<mode>[,<mode>]] of
//        auto / semi / pump - the selector modes while the installed receiver look lists none; look list > BASE selector >
//        the gun's own mode; pump only on a shotgun, bolt / lever guns never switch). A GUN gun: BASE overrides the GUN line's value. A REPLACE gun: its
//        slot gets the core row with only these fields replaced (everything else stays the core's). Unknown field, bad
//        value, twice or no gun above: that line is refused. No BASE line = exactly the previous rows.
//        Fire interval by action: automatic -> rate; semi -> semiInterval if > 0, else rate; bolt / lever -> the cycle clip
//        (TIME / CLIP) gates the next shot, rate is the floor between shots; shotguns: the SHOTGUN action (pump / semi /
//        auto) picks the input behaviour and the same rule gives the interval (SHOTGUN carries no rate value).
//   SIGHTLINE|<plugin>|<0xlocal>|<rear x,y,z>|<front x,y,z>   the gun's own sight
//        line with no sight look installed (GUN or REPLACE above, once; same checks as sightline). Used while no installed
//        look has a sightline and no installed look is of kind sight / scope (other parts do not block it).
//   SIGHTEYE|<plugin>|<0xlocal>|<distance 3-40>   the eye-to-sight distance of the gun's own sight line (look
//        '-' - no sight look installed); GUN or REPLACE above, once. A stored EYECAL comes first, the MCM value last.
//   MODANCHOR|...|<look list>|<look id>|shift|<x>|<y>|<z>   the look moves the muzzle connection (barrel length);
//        the bare muzzle follows every installed shift, a look naming <parent position> follows the shift of the look there
//   MODFOLLOW|<plugin>|<0xlocal>|<parent position>|<names>   (Z3-F01): base model nodes / shapes
//        (comma list, 1-16; the gun's own 3D only, never look clones / IED) follow the shift of the look installed at that
//        position like a look naming it (e.g. the NIF's own flash hider on a 10" barrel); removing the look puts them back
//   MODANCHOR|...|<look list>|<look id>|magazine|<donor nif>|<drop piece>|<12 numbers as MAGAZINE>   the
//   MODANCHOR|...|<look list>|<look id>|magpiece|<shape>|<vertices>|<triangles>|<body>|<mag>   (1-8)  look's own magazine visual
//   MODANCHOR|<plugin>|<0xlocal>|<look list>|<look id>|place|<r00,r01,r02,r10,r11,r12,r20,r21,r22,tx,ty,tz,scale>   P5b: the
//        look NIF's transform when it is not pre-placed in the gun's frame (e.g. a Haze attachment with its ADD transform)
//   FEED|<plugin>|<0xlocal>|tube[|<slots 1-16>]   P4a: rounds go into a tube one at a time (the core shell-insertion reload, no shotgun
//        pellets); needs mode lever / bolt; an empty-tube load owes one lever cycle. on a shotgun (its SHOTGUN
//        line, else the base / replaced core gun's table) = a lever / bolt shotgun: the table's pellets / spread / falloff /
//        xp stay, its action is ignored (no pump: the lever / bolt cycle of the gun's mode); a magazine shotgun drops FEED.
//   MODGLOBAL|<plugin>|<0xlocal>|<position id>|<glob plugin>|<0xglob local>   P5d: while drawn, the GLOB holds the oar value
//        of the look at that position (0 = none); MODANCHOR|...|<list>|<look>|oar|<value> gives a look its value (OAR picks
//        per-sight aim clips on it)
//   MODSWAP|<plugin>|<0xlocal>|<look list>|<look id>|<original diffuse>|<new diffuse>|<new normal or ->|<glossiness or ->
//        P5c finish: while the look is installed every shape of the gun with that diffuse uses the new textures
//   MODKIND|<group>|<look list>|<kind>|<field>|<op>|<value>      common value of a kind (fields / ops as HazeWeaponMods.txt)
//   MODLOOK|<plugin>|<0xlocal>|<look list>|<look id>|<name>|<kind>|<nif>|<parent position>|<parent node>|<description>
//   MODVALUE|<plugin>|<0xlocal>|<look list>|<look id>|<field>|<op>|<value>   exception of one look (replaces the kind's
//        values of that field)
//   MODTIERVALUE|<plugin>|<0xlocal>|<look list>|<look id>|<tier 1-3>|<field>|pct|<value>
//        while the instance is at that absolute tier (loadout tier, 0 = the gun's base tier) this replaces the look's own pct
//        of that field (MODVALUE, else MODKIND). A MODLOOK above, a pct field (not an instance field), one line per tier +
//        field, at most 16 per look. The TIER factors, other looks / parts and the order (tier -> summed pct) are unchanged.
//   nif / parent are read for P5b (assembly); in P5a-2 a look changes values and the window only.
// the pack gun's own values (a REPLACE gun refuses both).
//   STAT|<plugin>|<0xlocal>|<field>|<value>   once per field; other fields stay the base gun's. recoil spread bloom max_spread
//        recovery crouch_spread moving_spread (UFGGunTuning ranges), ads_zoom (1-20), ads_spread_mult ads_max_spread_mult (0-1),
//        recoil_horizontal (0-10) recoil_horizontal_bias (-1-1), projectile_speed (0.25-4,: x the ammunition speed, NPCs too),
//        ads_fp_spread_mult (0-1,: first-person ADS spread share with the predicted aim point; else the base gun's HazeADS
//        [FirstPersonSpreadMultiplier] value), equip_move_speed (-50-50,: SpeedMult points while equipped; else the base
//        gun's UFGGunTuning column 13)
//   TIER|<plugin>|<0xlocal>|<2-3>|<field>|<target>|<base>   as HazeWeaponMods TIER (fields damage recoil spread bloom
//        max_spread recovery rpm pellet_h pellet_v critical_base). Any TIER line: the gun upgrades by its own targets and
//        its SHOP tier need not be the base gun's.
// same-form replacement of a core gun by a new model.
//   REPLACE|<target plugin>|<0xtarget local>|<resource plugin>   the core gun (an active row, not the Akimbo) keeps its slot,
//        row, keywords, shop / tier, stats, falloff and saved instances. The resource plugin (the pack's
//        own ESP, never the target plugin) must hold the winning override of the WEAP (its MODL / WNAM = the new model).
//        Lines after it name the target form like a GUN; taken: the model / animation ones POSE, MUZZLE, MAGAZINE /
//        MAGPIECE, MODSTYLE / MODLOOK / MODVALUE / MODANCHOR / MODSWAP / MODGLOBAL and the reload / action
//        ones TIME, CHAMBER, CLIP, FEED, PHASE. SHOP, MODS, VISUAL and FALLOFF are refused (inherited). Two packs replacing
//        one gun: neither is used.
// the pack's own shot motion and sounds (a REPLACE gun may use all).
//   SHOTVISUAL|<plugin>|<0xlocal>|<pack|haze>   pack: when the gun's PartMotion data started a shot clip in this view
//        (trigger|hazeshot|...), the Haze mesh visual recoil pulse is not added (gameplay recoil / spread / camera stay)
//        PartMotion side (its own file): trigger|hazeshot|<3p|1p>|<clip>, trigger|hazeshot.hip|... , trigger|hazeshot.ads|...
//        - started by the core once per proved cartridge of the held gun, never by a graph annotation; an add / addloop
//        clip plays on the body layer beside the part clip (a body recoil layer + the bolt / trigger clip of one shot)
//   SOUND|<plugin>|<0xlocal>|fire|<2D plugin>|<0x2D>|<3D plugin>|<0x3D>     the shot sounds without the suppressor
//   SOUND|<plugin>|<0xlocal>|silent|<2D plugin>|<0x2D>|<3D plugin>|<0x3D>   with it (instead of Haze 0x2007 / 0x2011)
//        per shot like the suppressor (the WEAP SNAM / XNAM need not change); both forms must resolve, else Haze's stays
//   SOUND|<plugin>|<0xlocal>|common|<names>   Haze common sounds off for this gun (comma list, once): reload (the reload
//        sound), cycle (bolt / cycle sound), magout, magin, charge (charging handle / slide), insert (tube round), dry
//   CUE|<plugin>|<0xlocal>|<3p|1p>|<PartMotion clip id>|<time s>|<sound plugin>|<0xSNDR>   a sound when that clip of that
//        view passes the time (at most 1024 per gun); a cancelled / interrupted clip plays none of its later cues
//   CUESTOP|<plugin>|<0xlocal>|<3p|1p>|<clip id>|<time s>|<sound plugin>|<0xSNDR>   FO4 SoundStop - when
//        that clip passes the time, every handle of that sound a CUE / CUELOOP of the held gun started stops
//   CUELOOP|<plugin>|<0xlocal>|<3p|1p>|<clip id>|<sound plugin>|<0xSNDR>   while that clip plays in the shown view the
//        (looping) SNDR plays once - a loop-end clip going round does not restart it; the clip ending / changing, a view
//        change, sheathing or another gun stops it. CUE, CUESTOP and CUELOOP share the 1024 lines of a gun.
// (R01): the pack owns the ADS aim line of its gun.
//   AIMLOCK|<plugin>|<0xlocal>|off|<fp|tp|both>   the Haze aim lock (barrel +Y turned onto the camera ray) is not applied
//        to this gun in those views (its HKX aligns each sight); once per gun. MCM [AimLock] off still turns it off for all.
// last-round bolt hold open, an explicit opt-in per gun (a bolt / pump /
// lever "cycling" gun does NOT get it by itself). The pose lives in the gun's PartMotion clips (node names, open transforms).
//   BOLTHOLD|<plugin>|<0xlocal>|<1p hold clip|->|<3p hold clip|->   a PartMotion clip (end mode hold) of that view whose
//        tracks put the bolt node(s) at the locked-back pose; "-" = none in that view (not both); once per gun. The core
//        keeps it on the part player whenever the gun is held open and no other part clip of that view plays:
//        held open = no round in the gun, or a charging handle / bolt action still owed (also after a magazine was seated -
//        a full magazine alone never closes it), or an empty-kind reload whose charge (HazeChargeDone) is not proved yet.
//        Any other part clip (reload / charge / cycle) owns the nodes while it plays (it starts from its own first frame);
//        when it ends and the gun is still held open, the hold clip comes back in the same update. Closed = the nodes'
//        model pose. State, not a saved flag: save / load, cancel, view change, a rebuilt 3D re-derive it.
//   BOLTCOCK|<plugin>|<0xlocal>|<1p clip|->|<3p clip|->   an open-bolt gun's rest pose -
//        the same hold clip machinery with the opposite state: the clip (bolt node(s) at the rearward, cocked pose) stays on
//        while the gun has rounds and no charge owed; empty (the last round ran the bolt forward) = the model pose. Which
//        nodes move is the clip's (Uzi / M249 bolt only - their handles do not reciprocate). Once; not with BOLTHOLD. The
//        shot clips should start and end at the rearward pose; BOLTLAST may give the last shot a clip that ends forward.
//   BOLTLAST|<plugin>|<0xlocal>|<1p|3p>|<shot clip>|<last clip>   the shot that fires the last round (the gun is empty
//        after it) starts <last clip> instead of <shot clip> (a clip a hazeshot trigger of that view starts); at most 8.
//        A missing / unbindable last clip falls back to the shot clip. Hold / last clips may move weapon-model nodes only
//        (a clip that would move a body bone is stopped). Without BOLTHOLD / BOLTCOCK the BOLTLAST lines do nothing.
// base     an active core row the gun borrows every system the pack does not describe yet (animation family, shotgun
//           feed, distance falloff, ...). The Akimbo cannot be a base.
// perkClass assault smg pistol dmr sniper shotgun - the Marksmanship class the gun's perks follow (decided:
//           a new gun group of a pack names the existing group whose perks it gets)
// ammo      0..5 - the core ammunition class it fires (standard/silver ammo, casing); independent of perkClass
// mode      automatic semi bolt lever (lever = worked after every shot like a bolt, with the pack's own clips)
// Records of an unknown type are ignored (a newer pack on an older core keeps the parts it understands); a malformed
// known record rejects only that record. Pure: no game types, also the test target.
namespace hazePack {
inline constexpr std::string_view format = "haze-gun-pack/v1";
inline constexpr std::array<std::string_view, 6> perkClassNames{"assault", "smg", "pistol", "dmr", "sniper", "shotgun"};
// recoil = vertical; recoil_horizontal (degrees per shot) and recoil_horizontal_bias (-1 left .. 0 random .. +1 right).
// projectile_speed = the scale of the ammunition's projectile speed (0.25-4; also for NPC shots).
inline constexpr std::array<std::string_view, 15> statNames{"recoil", "spread", "bloom", "max_spread", "recovery", "crouch_spread", "moving_spread",
                                                            "ads_zoom", "ads_spread_mult", "ads_max_spread_mult", "recoil_horizontal", "recoil_horizontal_bias",
                                                            "projectile_speed", "ads_fp_spread_mult", "equip_move_speed"};   // equip_move_speed
inline constexpr std::array<double, 15> statMin{0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, -1, .25, 0, -50}, statMax{10, 10, 10, 15, 30, 2, 4, 20, 1, 1, 10, 1, 4, 1, 50};
inline int statOf(std::string_view s) { for (std::size_t i = 0; i < statNames.size(); ++i) if (statNames[i] == s) return static_cast<int>(i); return -1; }
inline constexpr std::array<std::string_view, 9> postureNames{"reloadFirst", "reloadThird", "reloadThirdSneak", "cycleFirst", "cycleThird", "cycleThirdSneak",
    "afterloadFirst", "afterloadThird", "afterloadThirdSneak"};   // the PHASE afterload close per view

struct Shop { int price = 0; unsigned tier = 1; bool gift = false; };
inline constexpr std::size_t maxExtPositions = 16, maxExtLooks = 256;   // 12 -> 16 (receiver);
// R01 (SMG 528, 167 looks): 128 -> 256 looks. Indices are std::int16_t, saves use the look id strings.
static_assert(maxExtLooks <= 32767, "look indices are std::int16_t");
struct ExtPosition { std::string id, name, list, kitPlugin; unsigned kitLocal = 0; std::vector<std::string> hides;
                     bool hasDefault = false, free = false; int defaultLook = -1; std::string defaultName;   // (per gun)
                     bool kitPending = false; };   // another plugin's kit, checked by settleKits against the whole pack
struct ExtDefault { std::string position, look, name; bool hasDefault = false; int cost = -1; };   // parse state (cost 0 kit, 1 free)
struct TextureSwap { std::string original, diffuse, normal; std::optional<float> glossiness; };   // P5c
struct Magazine;
struct HandSeat { unsigned id = 0; std::array<float, 3> t{}; std::array<float, 4> q{0, 0, 0, 1}; };   // R03
struct SeatOffset { unsigned id = 0; std::array<float, 3> d{}; };
// "x,y,z" rear and front of a sight line; |v| <= 500, length >= 1, <= 10 deg from +Y.
inline bool sightPoints(std::string_view rear, std::string_view front, std::array<float, 6>& v) {
    bool ok = true;
    for (int k = 0; k < 2 && ok; ++k) { std::size_t n = 0;
        for (std::string_view s = k ? front : rear; ok;) { const auto c = s.find(','); double x = 0;
            ok = n < 3 && hazeGunTable::number(s.substr(0, c), -500, 500, x); if (ok) v[3 * k + n++] = static_cast<float>(x);
            if (c == std::string_view::npos) break; s.remove_prefix(c + 1); }
        ok = ok && n == 3; }
    const double dx = v[3] - v[0], dy = v[4] - v[1], dz = v[5] - v[2], len = std::sqrt(dx * dx + dy * dy + dz * dz);
    return ok && len >= 1 && dy / len >= 0.98480775301;   // cos 10 deg
}
struct BoltLast { bool first = false; std::string shot, last; };   // BOLTLAST (clip ids, lower case)
// A PartMotion clip id as a pack line names it: 1-64 of a-z 0-9 _ . - (lower-cased); "-" alone is "none".
inline bool clipToken(std::string_view s, std::string& out) {
    if (s.empty() || s.size() > 64) return false;
    out.clear();
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) return false;
        out += c;
    }
    return true;
}
struct Flashlight { std::array<float, 3> lens{}, direction{}; std::string plugin; unsigned local = 0;
                    std::string tube; float tubeDepth = 0; };                                      // MODANCHOR flashtube
// a bipod / stock look's open-fold state. kind 0 bipod, 1 stock,: 2 sight (iron sights;
// every sight look of the gun folds together, a folded one gives no sight data - sightLooks). The names are hidden in that
// state (and shown in the other); effects add on top of the look's own while the state (and condition) holds.
struct FoldEffect { bool folded = false, crouchStill = false; hazeMods::Effect effect; bool notCrouchStill = false; };   // not_crouch_still
struct Fold { unsigned kind = 0; std::vector<std::string> openHides, foldedHides; std::vector<FoldEffect> effects; std::optional<bool> startFolded{}; };   // MODSTATEDEFAULT (none = open)
struct TierEffect { std::uint8_t tier = 0; hazeMods::Effect effect; };   // MODTIERVALUE
inline constexpr unsigned foldKinds = 3, foldSight = 2;   //
// MODANCHOR altsight - a look's second sight
struct AltSight { std::array<float, 6> line{}; float zoom = 1.f; int oar = 0; float eyeDistance = 0.f; };
struct LaserAim { std::string shape; std::array<float, 3> start{}, axis{}; float length = 0; std::string dot; };   // MODANCHOR laserbeam
struct PartClip { bool first = false; std::string from, to; };   // MODPARTCLIP of a look (first = 1p)
struct ExtLook { std::string list, id, name, kind, nif, parentPosition, parentNode, description; std::vector<hazeMods::Effect> effects; std::optional<std::array<float, 3>> muzzle; std::optional<std::array<float, 13>> place; std::vector<TextureSwap> swaps; int oar = 0;
                 std::optional<std::array<float, 3>> shift; std::shared_ptr<Magazine> magazine; std::vector<SeatOffset> seatOffsets;
                 std::optional<std::array<float, 6>> sightline;   // (sightline)
                 int eyeRef = -1; float eyeDistance = 0.f;           // MODANCHOR eyeref rear|front (-1 = front for a look), eyedistance 3-40
                 bool laser = false; std::vector<std::string> laserBeams, laserHides;
                 std::optional<std::array<float, 3>> laserColor;                        // MODANCHOR laser <r,g,b> (dot colour)
                 std::vector<LaserAim> laserAims;                                       // MODANCHOR laserbeam
                 bool free = false;                                                     // MODCOST ...|look|<id>|free
                 std::vector<std::string> blockNames; std::vector<int> blocks;          // MODBLOCK (parse state, resolved positions)
                 std::array<std::optional<std::array<double, 3>>, 18> times{};          // MODTIME (lookTimeNames order): length, sound, attach
                 std::optional<Flashlight> flashlight;
                 std::vector<std::string> glowShapes;                                   // MODANCHOR flashglow (lit while the flashlight is on)
                 std::optional<std::array<float, 3>> glowColor; float glowMult = 50.f;  // = the shape's own colour (else white), 50
                 std::string gunName;                                                   // MODGUNNAME (the item's gun name)
                 std::vector<PartClip> partClips;                                       // MODPARTCLIP (lower-case ids)
                 std::optional<AltSight> alt;                                           // MODANCHOR altsight
                 std::vector<std::string> hideNodes;                                    // MODANCHOR hide
                 std::optional<Fold> fold;                                              // MODANCHOR fold / MODSTATEVALUE
                 std::vector<TierEffect> tierEffects; };                                // MODTIERVALUE
struct ExtGlobal { std::string position, plugin; unsigned local = 0; };   // P5d
// Texture path key: lower case, '\\' separators, without a leading data\\ / textures\\ (so NIF and pack spellings meet).
inline std::string textureKey(std::string_view p) {
    std::string s; s.reserve(p.size());
    for (char c : p) s += c == '/' ? '\\' : (c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    for (std::string_view pre : {std::string_view("data\\"), std::string_view("textures\\")}) if (s.rfind(pre, 0) == 0) s.erase(0, pre.size());
    return s;
}
// MAGTHROWV - the throw velocity (gun frame, units / s) and spin rate (rad / s) while part clip `clip` plays
struct ThrowVelocity { std::string clip; std::array<float, 3> v{}; float spin = 0; };
struct MagDrop { std::string node; std::array<float, 12> box{}; bool thrown = false; std::vector<ThrowVelocity> velocities; };   // MAGDROP; MAGTHROW; MAGTHROWV
inline constexpr std::size_t maxThrows = 4;
struct ShotDrop { std::string clip; float at = 0; };                  // SHOTDROP (clip id lower case)
struct ExtFollow { std::string position; std::vector<std::string> names; };   // MODFOLLOW
struct ExtLookCost { std::string position, look; bool free = false; };
// G07-RAIL-01: parse state (names) and the resolved rules (indices; -1 = the default state).
struct ExtAllowLine { std::string child, parent, parentLook, looks; };
struct ExtVariantLine { std::string child, childLook, parent, parentLook, display; };
struct ExtAllow { int parentLook = -1; bool all = false; std::vector<int> looks; };
struct ExtVariant { int childLook = -1, parentLook = -1, display = -1; };
// the rules of one parent position; ExtDepend = the first parent + `more` parents (definition order).
struct ExtParentRule { int parent = -1; std::vector<ExtAllow> allow; std::vector<ExtVariant> variants; };
struct ExtDepend : ExtParentRule { std::vector<ExtParentRule> more; };
template <class F> void eachParent(const ExtDepend& d, F&& f) { if (d.parent < 0) return; f(static_cast<const ExtParentRule&>(d)); for (const auto& r : d.more) f(r); }
// 0-5 first person, 6-11 third person, 12-17 third person sneaking (same clip order).
inline constexpr std::array<std::string_view, 18> lookTimeNames{"reloadFirst", "tactical", "charge", "insert_empty", "insert_tactical", "cycle",
    "reloadThird", "tacticalThird", "chargeThird", "insert_emptyThird", "insert_tacticalThird", "cycleThird",
    "reloadThirdSneak", "tacticalThirdSneak", "chargeThirdSneak", "insert_emptyThirdSneak", "insert_tacticalThirdSneak", "cycleThirdSneak"};   // cycle   // MODTIME   // MODCOST ...|look| parse state
// BELT - the looks it applies to and the belt round nodes (next round first).
struct BeltLook { std::string list, id; };   // id "-" = nothing installed at a position of that list
struct Belt { bool any = false; std::vector<BeltLook> looks; std::vector<std::string> nodes; };
// (Bullpup): MODTIMEPAIR - a clip time for look A on position A together with look B on position B (-1 = default).
struct ExtTimePair { std::string posA, lookA, posB, lookB; int a = -1, b = -1, la = -1, lb = -1; std::size_t clip = 0; std::array<double, 3> t{}; };
struct ModExt { std::string group; std::vector<ExtPosition> positions; std::vector<ExtLook> looks; std::vector<ExtGlobal> globals; std::vector<ExtFollow> follows;
                std::vector<ExtDefault> defaults; std::vector<ExtLookCost> lookCosts;
                std::vector<ExtAllowLine> allowLines; std::vector<ExtVariantLine> variantLines;   // G07-RAIL-01 parse state
                std::vector<ExtDepend> depends; bool hasDepends = false;
                std::vector<ExtTimePair> timePairs; };   // MODTIMEPAIR (parse state, resolved at the end)                          // per position (resolved)   // defaults: parse state, applied to positions at the end
struct ExtKind { std::string list, kind; hazeMods::Effect effect; };
struct ExtException { std::string list, look; hazeMods::Effect effect; };
struct ExtGroup { std::string name; std::vector<ExtPosition> positions; std::vector<ExtKind> kinds; };
enum class Action { none, handle, slide, bolt, shotgun };
struct Chamber { bool closed = false; Action action = Action::none; };
struct Falloff { double start = 0, end = 0, minimum = 1; };
struct MagazinePiece { std::string shape, body, mag; unsigned vertices = 0, triangles = 0; };
struct Magazine { std::string donor; unsigned piece = 0; std::array<float, 12> drop{}; std::vector<MagazinePiece> pieces; };
// pack sounds. A descriptor is a SNDR of some plugin; 2D = the player's own (WEAP XNAM role),
// 3D = what others hear (SNAM role).
struct SoundRef { std::string plugin; unsigned local = 0; };
struct SoundPair { SoundRef twoD, threeD; };
struct Cue { bool first = false; std::string clip; float time = 0; SoundRef sound; std::uint8_t kind = 0; };   // a PartMotion clip of that view
inline constexpr std::uint8_t cuePlay = 0, cueStop = 1, cueLoop = 2;   // CUE, CUESTOP, CUELOOP
// The Haze common sounds a pack may turn off for its gun (SOUND|...|common|<names>).
namespace common {
inline constexpr unsigned reload = 1, cycle = 2, magout = 4, magin = 8, charge = 16, insert = 32, dry = 64;
inline constexpr std::array<std::pair<std::string_view, unsigned>, 7> names{{{"reload", reload}, {"cycle", cycle}, {"magout", magout},
    {"magin", magin}, {"charge", charge}, {"insert", insert}, {"dry", dry}}};
}
inline constexpr std::size_t maxCues = 1024;   // was 512, 256 (128)
// SPINUP
struct Spinup { float up = 0, down = 0; std::string globPlugin; unsigned globLocal = 0; };
struct Gun {
    std::string plugin, name, origin, pack;   // pack = the PACK name of its file
    long long fileTime = 0;   // the text file's write time (the newest of several REPLACE files wins)
    unsigned local = 0, base = 0, perkClass = 0, ammo = 0;
    int baseRow = -1, capacity = 0;
    ufg::FireMode mode = ufg::FireMode::automatic;
    bool lever = false;
    double rate = 1, semiInterval = 0;
    std::array<std::optional<hazeGun::Timing>, 9> timing{};   // postureNames order (6-8 afterload close)
    std::optional<Shop> shop;                                 // P2
    bool baseMods = false;                                    // P2: MODS|...|base
    bool baseVisual = false;                                  // P2: VISUAL|...|base
    std::optional<Chamber> chamber;                           // P3
    std::optional<std::array<std::array<double, 2>, 2>> tacticalClip, chargeClip;   // [first person][sneak]
    std::optional<std::array<std::array<double, 2>, 2>> insertEmptyClip, insertTacticalClip;   // R02
    std::optional<std::array<float, 3>> muzzle;
    std::optional<Falloff> falloff;
    std::optional<Magazine> magazine;
    std::optional<ModExt> ext;                                // P5a-2 (resolved at the end of the file)
    bool tubeFeed = false;                                    // P4a: FEED|...|tube
    bool leverShotgun = false;                                // FEED tube on a shotgun (shotgun = its table, action not pump)
    int feedSlots = 0;                                        // P4a: insertions in the reload clip (0 = capacity)
    bool readyIdle = false;                                   // POSE|...|ready (own idle = ready pose, no hip-shot ADS hold)
    unsigned drawCycle = 0;                                   // DRAWCYCLE views (bit 1 first person, 2 third person)
    bool shotMotion = false;                                  // SHOTMOTION
    std::optional<Spinup> spinup;                             // SPINUP
    unsigned readyViews = 0;                                  // bit 1 = first person, bit 2 = third person (default fp)
    bool sneakMoveOwn = false;                                // POSE|...|sneakmove|own (keep the idle on a sneak-move hip shot)
    int afterLoadPhase = 0;                                   // PHASE|...|afterload|<20-99> (0 = cycle phase 2)
    bool afterLoadAlways = false;                             // (v14 A2): PHASE|...|afterload|<n>|always
    int clipLoadPhase = 0, clipLoadCount = 0;                 // PHASE|...|clipload|<20-99>|<N> (FEED tube: an N-round clip load)
    unsigned baseSet = 0;                                     // BASE fields given (bit = baseFields index)
    std::uint8_t selectorCode = 0;                            // BASE selector (hazeAttach::selectorCode, 0 = none)
    bool replace = false;                                     // REPLACE (plugin / local = the core target, baseRow its row)
    std::string resource;                                     //   the pack plugin holding the WEAP override (the new model)
    std::array<std::optional<double>, 15> stats{};            // STAT, statNames order (12,: 13,: 14,: 15)
    std::optional<std::array<hazeMods::TierStep, hazeMods::maxTier + 1>> tiers;   // TIER
    std::vector<ExtException> extExceptions;                  // P5a-2 parse state
    bool packShotVisual = false;                              // SHOTVISUAL|...|pack
    std::optional<SoundPair> fireSound, silentSound;          // SOUND|...|fire / silent
    unsigned commonOff = 0;                                   // SOUND|...|common (Common bits)
    std::vector<Cue> cues;                                    // CUE
    unsigned aimLockOff = 0;                                  // AIMLOCK|...|off (bit 1 = first person, 2 = third)
    std::vector<HandSeat> handSeats;                          // R03: MAGHAND
    double drawSettle = 0;                                    // H01: DRAWSETTLE timeout (0 = none)
    bool boltHold = false;                                    // BOLTHOLD given (or BOLTCOCK)
    bool boltCocked = false;                                  // BOLTCOCK - held while cocked, not while empty
    std::array<std::string, 2> boltHoldClip{};                // [0] third person, [1] first person ("" = none)
    std::vector<BoltLast> boltLast;                           // BOLTLAST
    std::vector<MagDrop> magDrops;                            // MAGDROP
    std::array<std::vector<ShotDrop>, 2> shotDrop;            // SHOTDROP [0] third person, [1] first person (up to 4 clips each)
    std::optional<std::array<float, 6>> sightline;            // SIGHTLINE (default sight line)
    float sightEye = 0.f;                                     // SIGHTEYE (0 = none)
    std::optional<hazeShotgun::ShotgunSpec> shotgun;          // R10: SHOTGUN (wins over the base gun's table)
    std::optional<Belt> belt;                                 // BELT
};
struct Result {
    std::string pack;
    std::vector<Gun> guns;
    unsigned rejected = 0, ignored = 0;
    bool fileRejected = false;
    std::vector<std::string> errors;
};

inline int perkClassOf(std::string_view s) { for (std::size_t i = 0; i < perkClassNames.size(); ++i) if (perkClassNames[i] == s) return static_cast<int>(i); return -1; }
inline int postureOf(std::string_view s) { for (std::size_t i = 0; i < postureNames.size(); ++i) if (postureNames[i] == s) return static_cast<int>(i); return -1; }
inline bool modeOf(std::string_view s, ufg::FireMode& mode, bool& lever) {
    lever = false;
    if (s == "automatic") mode = ufg::FireMode::automatic;
    else if (s == "semi") mode = ufg::FireMode::semi;
    else if (s == "bolt") mode = ufg::FireMode::bolt;
    else if (s == "lever") { mode = ufg::FireMode::bolt; lever = true; }
    else return false;
    return true;
}
// the phase a tube reload starts with - the clip load value when it fits (room and rounds for N), else 3.
inline constexpr int clipLoadStart(int clipPhase, int clipRounds, int capacity, int loaded, int available) {
    return clipPhase && clipRounds > 0 && capacity - loaded >= clipRounds && available - loaded >= clipRounds ? clipPhase : 3;
}
// the BASE field table. parse: check the text and set the pack entry (nothing on failure); row: copy that field
// from the entry into a gameplay row (the REPLACE slot's own row). Add a field = add one row here.
struct BaseField { const char* name; bool (*parse)(Gun&, std::string_view); void (*row)(Variant&, const Gun&); };
inline bool baseCapacity(Gun& g, std::string_view v) { int x = 0; if (!hazeGunTable::integer(v, 1, 500, x)) return false; g.capacity = x; return true; }
inline bool baseMode(Gun& g, std::string_view v) { ufg::FireMode m{}; bool lever = false; if (!modeOf(v, m, lever)) return false; g.mode = m; g.lever = lever; return true; }
inline bool baseRate(Gun& g, std::string_view v) { double x = 0; if (!hazeGunTable::number(v, .001, 20, x)) return false; g.rate = x; return true; }
inline bool baseSemiInterval(Gun& g, std::string_view v) { double x = 0; if (!hazeGunTable::number(v, 0, 10, x)) return false; g.semiInterval = x; return true; }
// (v14 A7): the row name (HUD). The row lambda keeps the core name - the loader stores the text and points the
// REPLACE row at it (GunPacks.h bindReplace); a GUN gun uses g.name as before.
inline bool baseName(Gun& g, std::string_view v) {
    if (v.empty() || v.size() > 100) return false;
    for (unsigned char c : v) if (c < 0x20) return false;
    g.name = std::string(v); return true;
}
inline constexpr std::size_t baseNameField = 4;
// the gun's selector list when the receiver look has none (hazeAttach::selectorCode).
inline bool baseSelector(Gun& g, std::string_view v) {
    const auto c = hazeAttach::selectorCode(v, hazeMods::actionNames); if (!c) return false;
    g.selectorCode = static_cast<std::uint8_t>(*c); return true;
}
inline constexpr std::size_t baseSelectorField = 5;
inline const std::array<BaseField, 6> baseFields{{
    {"capacity", baseCapacity, [](Variant& r, const Gun& g) { r.capacity = g.capacity; }},
    {"mode", baseMode, [](Variant& r, const Gun& g) { r.mode = g.mode; }},
    {"rate", baseRate, [](Variant& r, const Gun& g) { r.rate = g.rate; }},
    {"semiInterval", baseSemiInterval, [](Variant& r, const Gun& g) { r.semiInterval = g.semiInterval; }},
    {"name", baseName, [](Variant&, const Gun&) {}},
    {"selector", baseSelector, [](Variant&, const Gun&) {}},   // read at run time (hazePacks::baseSelector)
}};
inline int baseFieldIndex(std::string_view s) { for (std::size_t i = 0; i < baseFields.size(); ++i) if (s == baseFields[i].name) return static_cast<int>(i); return -1; }
// The REPLACE slot's row: the core row with only the BASE fields of the entry (no BASE: the core row unchanged).
inline Variant replaceRow(const Variant& core, const Gun& g) {
    Variant v = core; for (std::size_t i = 0; i < baseFields.size(); ++i) if (g.baseSet & (1u << i)) baseFields[i].row(v, g); return v;
}
// "capacity 6, rate 0.15" - the BASE fields of an entry (logs, verify_pack: "base <field> <value> (pack)").
inline std::string baseSummary(const Gun& g) {
    std::string s; char b[64];
    for (std::size_t i = 0; i < baseFields.size(); ++i) {
        if (!(g.baseSet & (1u << i))) continue;
        const std::string_view n = baseFields[i].name;
        if (n == "capacity") std::snprintf(b, sizeof b, "capacity %d", g.capacity);
        else if (n == "mode") std::snprintf(b, sizeof b, "mode %s", g.lever ? "lever" : g.mode == ufg::FireMode::bolt ? "bolt" : g.mode == ufg::FireMode::semi ? "semi" : "automatic");
        else if (n == "rate") std::snprintf(b, sizeof b, "rate %g", g.rate);
        else if (n == "name") std::snprintf(b, sizeof b, "name %.50s", g.name.c_str());
        else if (n == "selector") {   // "selector auto,semi"
            std::string m; for (unsigned c = g.selectorCode; c % 4; c /= 4) { if (!m.empty()) m += ','; m += hazeMods::actionNames[c % 4 - 1]; }
            std::snprintf(b, sizeof b, "selector %s", m.c_str());
        }
        else std::snprintf(b, sizeof b, "semiInterval %g", g.semiInterval);
        if (!s.empty()) s += ", ";
        s += b;
    }
    return s;
}
inline bool pluginName(std::string_view s) {
    if (s.size() < 5 || s.size() > 200) return false;
    const auto ext = s.substr(s.size() - 4);
    auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    std::string e; for (char c : ext) e += lower(c);
    if (e != ".esp" && e != ".esm" && e != ".esl") return false;
    for (char c : s) if (c == '|' || c == '\\' || c == '/' || static_cast<unsigned char>(c) < 32) return false;
    return true;
}
inline bool samePlugin(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        auto x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}
inline bool sameForm(const Gun& g, std::string_view plugin, unsigned local) {
    if (g.local != local || g.plugin.size() != plugin.size()) return false;
    for (std::size_t i = 0; i < plugin.size(); ++i) {
        auto a = g.plugin[i], b = plugin[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

// Parses one pack file; `already` holds guns of files read before (a form may be defined once over all packs).
inline Result parse(std::istream& in, std::string_view origin, const std::vector<Gun>& already = {}) {
    Result r; std::string line; unsigned lineNo = 0; bool header = false;
    std::vector<ExtGroup> groups;   // P5a-2, this file only
    auto effectOf = [](std::string_view field, std::string_view op, std::string_view value, hazeMods::Effect& e) {
        const auto f = hazeMods::fieldFrom(field); const auto o = hazeMods::opFrom(op); double v = 0;
        if (f && o && hazeMods::instanceField(*f)) { const auto x = hazeMods::fieldEffect(*f, *o, value); if (!x) return false; e = *x; return true; }   // R2
        if (!f || !o || !hazeGunTable::number(value, -1000, 1000, v)) return false;
        if (!hazeMods::effectShapeOk(*f, *o, static_cast<float>(v))) return false;   // the EFFECT shape check
        e = {*f, *o, static_cast<float>(v)}; return true;
    };
    auto groupOf = [&](std::string_view name) -> ExtGroup& {
        for (auto& g : groups) if (g.name == name) return g;
        groups.push_back({std::string(name), {}, {}}); return groups.back();
    };
    auto reject = [&](const char* why) { ++r.rejected; r.errors.push_back(std::string(origin) + ":" + std::to_string(lineNo) + ": " + why); };
    while (std::getline(in, line)) {
        ++lineNo; if (lineNo == 1 && line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
        std::string_view v(line); while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.remove_suffix(1);
        if (v.size() > 8192) { reject("line longer than 8192 characters"); continue; }
        if (v.empty() || v.front() == '#') continue;
        const auto f = hazeGunTable::split(v);
        if (!header) {
            if (f.size() < 3 || f[0] != "PACK" || f[1] != format || f[2].empty()) {
                r.fileRejected = true; reject("first record must be PACK|haze-gun-pack/v1|<name>"); return r;
            }
            r.pack = std::string(f[2]); header = true; continue;
        }
        if (f[0] == "GUN") {
            Gun g; g.origin = std::string(origin) + ":" + std::to_string(lineNo);
            if (f.size() != 11) { reject("GUN needs 11 fields"); continue; }
            if (!pluginName(f[1]) || !hazeGunTable::local(f[2], g.local) || g.local > 0xFFFFFF) { reject("GUN plugin or form id invalid"); continue; }
            g.plugin = std::string(f[1]);
            if (!hazeGunTable::local(f[3], g.base) || (g.baseRow = hazeGunTable::row(g.base)) < 0 ||
                hazeGun::traitDefaults[g.baseRow].status != hazeGun::Status::active || hazeGun::akimbo(g.base)) { reject("GUN base is not an active core gun (the Akimbo cannot be a base)"); continue; }
            const int pc = perkClassOf(f[4]);
            int ammo = -1;
            if (pc < 0) { reject("GUN perkClass unknown"); continue; }
            if (!hazeGunTable::integer(f[5], 0, hazeAmmo::count - 1, ammo)) { reject("GUN ammo class out of range"); continue; }
            if (!modeOf(f[6], g.mode, g.lever)) { reject("GUN mode unknown"); continue; }
            if (!hazeGunTable::integer(f[7], 1, 500, g.capacity) || !hazeGunTable::number(f[8], .001, 20, g.rate) || !hazeGunTable::number(f[9], 0, 10, g.semiInterval)) { reject("GUN value out of range"); continue; }
            if (f[10].empty() || f[10].size() > 100) { reject("GUN name empty or too long"); continue; }
            g.perkClass = static_cast<unsigned>(pc); g.ammo = static_cast<unsigned>(ammo); g.name = std::string(f[10]);
            bool dup = false;
            for (const auto& o : r.guns) dup |= sameForm(o, g.plugin, g.local);
            for (const auto& o : already) dup |= sameForm(o, g.plugin, g.local);
            if (dup) { reject("GUN form defined twice"); continue; }
            r.guns.push_back(std::move(g));
        } else if (f[0] == "REPLACE") {   // same-form replacement of a core gun
            Gun g; g.origin = std::string(origin) + ":" + std::to_string(lineNo); g.replace = true;
            if (f.size() != 4) { reject("REPLACE needs 4 fields"); continue; }
            if (!pluginName(f[1]) || !hazeGunTable::local(f[2], g.local) || g.local > 0xFFFFFF || !pluginName(f[3])) { reject("REPLACE target plugin, form id or resource plugin invalid"); continue; }
            if (samePlugin(f[1], f[3])) { reject("REPLACE resource plugin must be the pack plugin, not the target plugin"); continue; }
            g.plugin = std::string(f[1]); g.resource = std::string(f[3]); g.base = g.local;
            g.baseRow = hazeGunTable::row(g.local);
            if (g.baseRow < 0 || !samePlugin(g.plugin, variantDefaults[g.baseRow].owner) || hazeGun::traitDefaults[g.baseRow].status != hazeGun::Status::active || hazeGun::akimbo(g.local)) {
                reject("REPLACE target is not an active core gun (the Akimbo cannot be replaced)"); continue; }
            g.name = variantDefaults[g.baseRow].name; g.capacity = variantDefaults[g.baseRow].capacity; g.mode = variantDefaults[g.baseRow].mode;
            bool dup = false;
            for (const auto& o : r.guns) dup |= sameForm(o, g.plugin, g.local);
            for (const auto& o : already) dup |= sameForm(o, g.plugin, g.local) && !o.replace;   // another pack's REPLACE: a conflict, resolved after all files
            if (dup) { reject("REPLACE form defined twice"); continue; }
            r.guns.push_back(std::move(g));
        } else if (f[0] == "BASE") {   // (request): the gun's own base value, one field per line
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 5 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject("BASE needs 5 fields and a GUN or REPLACE above"); continue; }
            const int i = baseFieldIndex(f[3]);
            if (i < 0) { reject("BASE field unknown (capacity, mode, rate, semiInterval, name, selector)"); continue; }
            if (g->baseSet & (1u << i)) { reject("BASE field given twice"); continue; }
            if (!baseFields[static_cast<std::size_t>(i)].parse(*g, f[4])) { reject("BASE value invalid for its field"); continue; }
            g->baseSet |= 1u << i;
        } else if (f[0] == "DRAWCYCLE") {
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 4 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            const unsigned views = f.size() == 4 ? (f[3] == "1p" ? 1u : f[3] == "3p" ? 2u : f[3] == "both" ? 3u : 0u) : 0u;
            if (!g || !views || g->drawCycle) { reject("DRAWCYCLE invalid (GUN or REPLACE above, 1p|3p|both, once)"); continue; }
            g->drawCycle = views;
        } else if (f[0] == "SHOTMOTION") {
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 4 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g || f[3] != "1" || g->shotMotion) { reject("SHOTMOTION invalid (GUN or REPLACE above, value 1, once)"); continue; }
            g->shotMotion = true;
        } else if (f[0] == "SPINUP") {   // (R1)
            unsigned local = 0; Gun* g = nullptr; double up = 0, down = 0; Spinup s;
            if ((f.size() == 5 || f.size() == 7) && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            bool ok = g && !g->spinup && hazeGunTable::number(f[3], .05, 10, up) && hazeGunTable::number(f[4], 0, 10, down);
            if (ok && f.size() == 7) {
                ok = pluginName(f[5]) && hazeGunTable::local(f[6], s.globLocal) && s.globLocal <= 0xFFFFFF &&
                     samePlugin(f[5], g->replace ? std::string_view(g->resource) : std::string_view(g->plugin));   // own plugin only (as MODGLOBAL)
                s.globPlugin = std::string(f[5]);
            }
            if (!ok) { reject("SPINUP invalid (GUN or REPLACE above, up 0.05-10 s, down 0-10 s, [own glob plugin|0xlocal], once)"); continue; }
            s.up = static_cast<float>(up); s.down = static_cast<float>(down); g->spinup = std::move(s);
        } else if (f[0] == "BELT") {
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() >= 5 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject("BELT needs a GUN or REPLACE above and at least one node"); continue; }
            if (g->belt) { reject("BELT given twice"); continue; }
            Belt b; bool ok = f.size() - 4 <= 32;
            if (f[3] == "*") b.any = true;
            else for (std::string_view list = f[3]; ok;) {
                const auto c = list.find(','); const auto item = list.substr(0, c); const auto slash = item.find('/');
                ok = slash != std::string_view::npos && slash > 0 && slash + 1 < item.size() && item.find('/', slash + 1) == std::string_view::npos;
                if (ok) b.looks.push_back({std::string(item.substr(0, slash)), std::string(item.substr(slash + 1))});
                if (c == std::string_view::npos) break;
                list.remove_prefix(c + 1);
            }
            for (std::size_t i = 4; ok && i < f.size(); ++i) {
                ok = !f[i].empty() && f[i].size() <= 128;
                for (const auto& n : b.nodes) ok = ok && n != f[i];
                if (ok) b.nodes.emplace_back(f[i]);
            }
            if (!ok || b.nodes.empty()) { reject("BELT invalid (looks * or <list>/<id>[,...], 1-32 unique node names)"); continue; }
            g->belt = std::move(b);
        } else if (f[0] == "SHOTGUN") {   // R10: the pack gun's own shotgun table
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 12 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject("SHOTGUN needs 12 fields and a GUN or REPLACE above"); continue; }
            if (g->shotgun) { reject("SHOTGUN given twice"); continue; }
            const unsigned ammoClass = g->replace ? variantDefaults[g->baseRow].cal : g->ammo;
            if (ammoClass != hazeShotgun::shotgunClass) { reject("SHOTGUN needs shotgun ammunition (ammo class 5)"); continue; }
            hazeShotgun::ShotgunSpec s;
            if (f[3] == "pump") s.action = hazeShotgun::ActionType::Pump;
            else if (f[3] == "semi") s.action = hazeShotgun::ActionType::SemiAutomatic;
            else if (f[3] == "auto") s.action = hazeShotgun::ActionType::Automatic;
            else { reject("SHOTGUN action must be pump, semi or auto"); continue; }
            if (f[4] == "shell") s.reload = hazeShotgun::ReloadType::ShellByShell;
            else if (f[4] == "magazine") s.reload = hazeShotgun::ReloadType::DetachableMagazine;
            else { reject("SHOTGUN reload must be shell or magazine"); continue; }
            int pellets = 0; double h = 0, vv = 0, start = 0, end = 0, minimum = 0, xp = 0;
            if (!hazeGunTable::integer(f[5], 1, hazeShotgun::MaxPellets, pellets) || !hazeGunTable::number(f[6], 0, 45, h) || !hazeGunTable::number(f[7], 0, 45, vv) ||
                !hazeGunTable::number(f[8], 0, 1000, start) || !hazeGunTable::number(f[9], 0, 2000, end) || !hazeGunTable::number(f[10], 0, 1, minimum) ||
                !hazeGunTable::number(f[11], 0, 10, xp) || end <= start) { reject("SHOTGUN value out of range (pellets 1-64, spread 0-45, start 0-1000 < end <= 2000 ft, min 0-1, xp 0-10)"); continue; }
            s.pellets = {static_cast<std::uint16_t>(pellets)}; s.spreadHorizontal = {h}; s.spreadVertical = {vv};
            s.falloff = {hazeShotgun::feet(start), hazeShotgun::feet(end), {minimum}}; s.xp = {xp};
            if (!hazeShotgun::valid(s)) { reject("SHOTGUN table invalid"); continue; }
            g->shotgun = s;
        } else if (f[0] == "STAT" || f[0] == "TIER") {
            const bool stat = f[0] == "STAT"; unsigned local = 0; Gun* g = nullptr;
            if (f.size() == (stat ? 5u : 7u) && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject(stat ? "STAT needs 5 fields and a GUN above" : "TIER needs 7 fields and a GUN above"); continue; }
            // (-11-23): a REPLACE gun may set its own base ADS zoom (STAT ads_zoom) - the core profile may be a scope
            // the new model does not have; every other STAT / TIER stays the core gun's.
            if (g->replace && !(stat && statOf(f[3]) == 7)) { reject("STAT / TIER: a REPLACE gun keeps the core gun's values (STAT ads_zoom only)"); continue; }
            if (stat) {
                const int i = statOf(f[3]); double v = 0;
                if (i < 0 || g->stats[i] || !hazeGunTable::number(f[4], statMin[i], statMax[i], v)) { reject("STAT invalid (field, range, once per field)"); continue; }
                g->stats[i] = v;
            } else {
                using F = hazeMods::Field; int tier = 0; double target = 0, base = 0;
                const auto fld = hazeMods::fieldFrom(f[4]);
                const bool allowed = fld && (*fld == F::damage || *fld == F::recoil || *fld == F::spread || *fld == F::bloom || *fld == F::maxSpread ||
                                             *fld == F::recovery || *fld == F::rpm || *fld == F::pelletH || *fld == F::pelletV || *fld == F::criticalBase);
                const double limit = !fld ? 0 : *fld == F::damage || *fld == F::criticalBase ? 65535 : *fld == F::rpm ? 5000 :
                                     *fld == F::pelletH || *fld == F::pelletV ? 180 : *fld == F::recovery ? 30 : *fld == F::maxSpread ? 15 : 10;
                const bool whole = fld && (*fld == F::damage || *fld == F::criticalBase);
                if (!allowed || !hazeGunTable::integer(f[3], 2, hazeMods::maxTier, tier) || !hazeGunTable::number(f[5], 0, limit, target) ||
                    !hazeGunTable::number(f[6], 0, limit, base) || !(base > 0) || (whole && (target != static_cast<long long>(target) || base != static_cast<long long>(base)))) {
                    reject("TIER invalid (tier 2-3, field, target / base in range, base > 0)"); continue; }
                if (!g->tiers) g->tiers.emplace();
                auto& step = (*g->tiers)[static_cast<std::size_t>(tier)]; const auto i = static_cast<std::size_t>(*fld);
                if (step.has[i]) { reject("duplicate TIER"); continue; }
                step.present = true; step.has[i] = true; step.factor[i] = static_cast<float>(target / base);
            }
        } else if (f[0] == "TIME") {
            unsigned local = 0; double len = 0, snd = 0, att = 0;
            if (f.size() != 7) { reject("TIME needs 7 fields"); continue; }
            Gun* g = nullptr;
            if (hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject("TIME names no GUN defined above in this file"); continue; }
            const int p = postureOf(f[3]);
            if (p < 0) { reject("TIME posture unknown"); continue; }
            if (g->timing[p]) { reject("duplicate TIME"); continue; }
            if (!hazeGunTable::number(f[4], .01, 30, len) || !hazeGunTable::number(f[5], 0, 30, snd) || !hazeGunTable::number(f[6], 0, 30, att)) { reject("TIME value out of range"); continue; }
            g->timing[p] = hazeGun::Timing{len, snd, att};
        } else if (f[0] == "DRAWSETTLE") {   // H01; a REPLACE gun may use it
            unsigned local = 0; Gun* g = nullptr; double t = 0;
            if (f.size() == 4 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g || g->drawSettle > 0 || !hazeGunTable::number(f[3], .5, 5, t)) { reject("DRAWSETTLE invalid (GUN above, timeout 0.5-5 s, once)"); continue; }
            g->drawSettle = t;
        } else if (f[0] == "MODGUNNAME") {
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 6 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            ExtLook* look = nullptr; if (g && g->ext) for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
            bool ok = look && look->gunName.empty() && !f[5].empty() && f[5].size() <= 64;
            if (ok) for (const char c : f[5]) ok &= static_cast<unsigned char>(c) >= 0x20 && c != 0x7F;
            if (!ok) { reject("MODGUNNAME invalid (MODLOOK above, name 1-64 characters, once per look)"); continue; }
            look->gunName = std::string(f[5]);
        } else if (f[0] == "MODPARTCLIP") {
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 8 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            ExtLook* look = nullptr; if (g && g->ext) for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
            const auto lowerId = [](std::string_view s) { std::string o(s); for (auto& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return o; };
            const bool first = f.size() == 8 && f[5] == "1p";
            const auto from = f.size() == 8 ? lowerId(f[6]) : std::string{}, to = f.size() == 8 ? lowerId(f[7]) : std::string{};
            bool ok = look && (first || f[5] == "3p") && !from.empty() && !to.empty() && from.size() <= 64 && to.size() <= 64 && from != to && look->partClips.size() < 32;
            if (ok) for (const char c : from + to) ok &= static_cast<unsigned char>(c) > 0x20 && c != 0x7F;
            if (ok) for (const auto& o : look->partClips) ok &= !(o.first == first && o.from == from);
            if (!ok) { reject("MODPARTCLIP invalid (MODLOOK above, 1p|3p, two different clip ids 1-64 characters, a clip once per look and view)"); continue; }
            look->partClips.push_back({first, from, to});
        } else if (f[0] == "MODBLOCK") {   // the position is resolved at the end
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 6 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            ExtLook* look = nullptr; if (g && g->ext) for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
            bool ok = look && !f[5].empty() && f[5].size() <= 64 && look->blockNames.size() < 16;
            if (ok) for (const auto& n : look->blockNames) ok &= n != f[5];
            if (!ok) { reject("MODBLOCK invalid (MODLOOK above, blocked position, once per position, at most 16 per look)"); continue; }
            look->blockNames.emplace_back(f[5]);
        } else if (f[0] == "MODALLOW" || f[0] == "MODVARIANT") {   // G07-RAIL-01: checked against the group at the end
            const bool allow = f[0] == "MODALLOW"; unsigned local = 0; Gun* g = nullptr;
            if (f.size() == (allow ? 7u : 8u) && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            bool ok = g && g->ext;
            for (std::size_t i = 3; ok && i < f.size(); ++i) ok = !f[i].empty() && f[i].size() <= (allow && i == 6 ? 4000u : 64u);
            if (ok && (allow ? g->ext->allowLines.size() : g->ext->variantLines.size()) >= 1024) ok = false;
            if (!ok) { reject(allow ? "MODALLOW invalid (GUN with MODSTYLE above, child position, parent position, parent look|-, looks,|*|-)"
                                    : "MODVARIANT invalid (GUN with MODSTYLE above, child position, child look|-, parent position, parent look|-, display look|-)"); continue; }
            if (allow) g->ext->allowLines.push_back({std::string(f[3]), std::string(f[4]), std::string(f[5]), std::string(f[6])});
            else g->ext->variantLines.push_back({std::string(f[3]), std::string(f[4]), std::string(f[5]), std::string(f[6]), std::string(f[7])});
        } else if (f[0] == "MODTIMEPAIR") {   // (Bullpup): a clip time for two positions together
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 11 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            int k = -1; for (std::size_t i = 0; i < lookTimeNames.size(); ++i) if (f.size() == 11 && lookTimeNames[i] == f[7]) k = static_cast<int>(i);
            double len = 0, snd = 0, att = 0;
            bool ok = g && g->ext && k >= 0 && !f[3].empty() && !f[5].empty() && f[3] != f[5] && !f[4].empty() && !f[6].empty() &&
                      hazeGunTable::number(f[8], .1, 30, len) && hazeGunTable::number(f[9], 0, len, snd) && hazeGunTable::number(f[10], 0, len, att);
            if (ok) for (const auto& o : g->ext->timePairs) ok &= !(o.posA == f[3] && o.lookA == f[4] && o.posB == f[5] && o.lookB == f[6] && o.clip == static_cast<std::size_t>(k));
            if (!ok) { reject("MODTIMEPAIR invalid (GUN with MODSTYLE above, position A, look A|-, position B (not A), look B|-, clip as MODTIME, length 0.1-30, sound / attach 0-length, once per pair and clip)"); continue; }
            ExtTimePair x; x.posA = std::string(f[3]); x.lookA = std::string(f[4]); x.posB = std::string(f[5]); x.lookB = std::string(f[6]);
            x.clip = static_cast<std::size_t>(k); x.t = {len, snd, att}; g->ext->timePairs.push_back(std::move(x));
        } else if (f[0] == "MODTIME") {   // magazine variant clips: a look's first-person clip time
            if (f.size() != 9) { reject("MODTIME needs 9 fields"); continue; }   // before any f[n]
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 9 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            ExtLook* look = nullptr; if (g && g->ext) for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
            int k = -1; for (std::size_t i = 0; i < lookTimeNames.size(); ++i) if (lookTimeNames[i] == f[5]) k = static_cast<int>(i);
            double len = 0, snd = 0, att = 0;
            const bool ok = look && k >= 0 && !look->times[static_cast<std::size_t>(k)] && hazeGunTable::number(f[6], .1, 30, len) &&
                            hazeGunTable::number(f[7], 0, len, snd) && hazeGunTable::number(f[8], 0, len, att);
            if (!ok) { reject("MODTIME invalid (MODLOOK above, reloadFirst|tactical|charge|insert_empty|insert_tactical|cycle [+Third|ThirdSneak], length 0.1-30, sound / attach 0-length, once per look and clip)"); continue; }
            look->times[static_cast<std::size_t>(k)] = std::array<double, 3>{len, snd, att};
        } else if (f[0] == "MODCOST" && f.size() == 7) {   // one look's cost
            unsigned local = 0; Gun* g = nullptr;
            if (hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            bool ok = g && g->ext && f[4] == "look" && !f[3].empty() && f[3].size() <= 64 && (f[6] == "free" || f[6] == "kit");
            if (ok) { bool known = false; for (const auto& l : g->ext->looks) known |= l.id == f[5]; ok = known; }
            if (ok) for (const auto& c : g->ext->lookCosts) ok &= !(c.position == f[3] && c.look == f[5]);
            if (!ok || g->ext->lookCosts.size() >= maxExtLooks) { reject("MODCOST look invalid (GUN with MODSTYLE above, position, look|<id of a MODLOOK above>|free|kit, once per look)"); continue; }
            g->ext->lookCosts.push_back({std::string(f[3]), std::string(f[5]), f[6] == "free"});
        } else if (f[0] == "MODDEFAULT" || f[0] == "MODCOST") {   // the position is checked at the end
            const bool def = f[0] == "MODDEFAULT";
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == (def ? 6u : 5u) && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g || !g->ext || f[3].empty() || f[3].size() > 64) { reject("MODDEFAULT / MODCOST invalid (GUN with MODSTYLE above, position)"); continue; }
            ExtDefault none{std::string(f[3])}; ExtDefault* d = &none; bool known = false;   // created only once a line is valid
            for (auto& o : g->ext->defaults) if (o.position == f[3]) { d = &o; known = true; }
            if (!known && g->ext->defaults.size() >= maxExtPositions) { reject("MODDEFAULT / MODCOST: too many positions"); continue; }
            if (def) {
                bool ok = !d->hasDefault && !f[4].empty() && f[4].size() <= 64 && !f[5].empty() && f[5].size() <= 100;
                if (ok && f[4] != "-") { ok = false; for (const auto& l : g->ext->looks) ok |= l.id == f[4]; }
                if (!ok) { reject("MODDEFAULT invalid (look id of a MODLOOK above or -, display name, once per position)"); continue; }
                d->hasDefault = true; d->look = std::string(f[4]); d->name = std::string(f[5]);
                if (!known) g->ext->defaults.push_back(none);
            } else {
                if (d->cost >= 0 || (f[4] != "free" && f[4] != "kit")) { reject("MODCOST invalid (free|kit, once per position)"); continue; }
                d->cost = f[4] == "free" ? 1 : 0;
                if (!known) g->ext->defaults.push_back(none);
            }
        } else if (f[0] == "SIGHTLINE") {   // R01; a REPLACE gun may use it
            unsigned local = 0; Gun* g = nullptr; std::array<float, 6> v{};
            if (f.size() == 5 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g || g->sightline || !sightPoints(f[3], f[4], v)) { reject("SIGHTLINE invalid (GUN above, rear x,y,z, front x,y,z, length >= 1, <= 10 deg from +Y, once)"); continue; }
            g->sightline = v;
        } else if (f[0] == "SIGHTEYE") {   // a REPLACE gun may use it
            unsigned local = 0; Gun* g = nullptr; double v = 0;
            if (f.size() == 4 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g || g->sightEye > 0.f || !hazeGunTable::number(f[3], 3, 40, v)) { reject("SIGHTEYE invalid (GUN above, eye distance 3-40, once)"); continue; }
            g->sightEye = static_cast<float>(v);
        } else if (f[0] == "BOLTHOLD" || f[0] == "BOLTLAST" || f[0] == "BOLTCOCK") {   // a REPLACE gun may use them; BOLTCOCK
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() >= 4 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (f[0] == "BOLTHOLD" || f[0] == "BOLTCOCK") {
                std::string fp, tp;
                const bool ok = g && f.size() == 5 && !g->boltHold && clipToken(f[3], fp) && clipToken(f[4], tp) && !(fp == "-" && tp == "-");
                if (!ok) { reject(f[0] == "BOLTHOLD" ? "BOLTHOLD invalid (GUN above, <1p hold clip|-> <3p hold clip|->, not both -, once, not with BOLTCOCK)"
                                                    : "BOLTCOCK invalid (GUN above, <1p cocked clip|-> <3p cocked clip|->, not both -, once, not with BOLTHOLD)"); continue; }
                g->boltHold = true; g->boltCocked = f[0] == "BOLTCOCK"; g->boltHoldClip[1] = fp == "-" ? "" : fp; g->boltHoldClip[0] = tp == "-" ? "" : tp;
            } else {
                BoltLast b; const bool view = f.size() == 6 && (f[3] == "1p" || f[3] == "3p");
                bool ok = g && view && clipToken(f[4], b.shot) && clipToken(f[5], b.last) && b.shot != "-" && b.last != "-" && g->boltLast.size() < 8;
                if (ok) { b.first = f[3] == "1p"; for (const auto& e : g->boltLast) ok &= !(e.first == b.first && e.shot == b.shot); }
                if (!ok) { reject("BOLTLAST invalid (GUN above, 1p|3p, shot clip, last clip, once per view and shot clip, at most 8)"); continue; }
                g->boltLast.push_back(std::move(b));
            }
        } else if (f[0] == "SHOTDROP") {
            unsigned local = 0; Gun* g = nullptr; double at = 0;
            if (f.size() == 6 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            const int v = f.size() == 6 ? (f[3] == "1p" ? 1 : f[3] == "3p" ? 0 : -1) : -1;
            std::string id(f.size() == 6 ? f[4] : std::string_view{}); for (auto& c : id) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            bool ok = g && v >= 0 && !f[4].empty() && f[4].size() <= 64 && hazeGunTable::number(f[5], 0, 30, at);
            if (ok) { const auto& list = g->shotDrop[static_cast<std::size_t>(v)]; ok = list.size() < 4; for (const auto& o : list) ok &= o.clip != id; }
            if (!ok) { reject("SHOTDROP invalid (GUN or REPLACE above, 1p|3p, part clip id, 0-30 s, once per clip, at most 4 per view)"); continue; }
            g->shotDrop[static_cast<std::size_t>(v)].push_back({std::move(id), static_cast<float>(at)});
        } else if (f[0] == "MAGDROP") {   // a REPLACE gun may use it
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 16 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            MagDrop d; bool ok = g && !f[3].empty() && f[3].size() <= 64 && g->magDrops.size() < 8;
            if (ok) for (const auto& o : g->magDrops) ok &= o.node != f[3];
            for (int i = 0; i < 12 && ok; ++i) { double x = 0; ok &= hazeGunTable::number(f[4 + i], -1000, 1000, x); d.box[i] = static_cast<float>(x); }
            ok = ok && d.box[9] > 0 && d.box[10] > 0 && d.box[11] > 0;
            if (!ok) { reject("MAGDROP invalid (GUN above, node, centre / long / thin axis, 3 half sizes > 0, at most 8, once per node)"); continue; }
            d.node = std::string(f[3]); g->magDrops.push_back(std::move(d));
        } else if (f[0] == "MAGTHROW") {
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 4 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            MagDrop* d = nullptr; std::size_t n = 0;
            if (g) for (auto& o : g->magDrops) { n += o.thrown; if (o.node == f[3]) d = &o; }
            if (!d || d->thrown || n >= maxThrows) { reject("MAGTHROW invalid (MAGDROP line of that node above, once per node, at most 4 per gun)"); continue; }
            d->thrown = true;
        } else if (f[0] == "MAGTHROWV") {
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 9 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            MagDrop* d = nullptr; if (g) for (auto& o : g->magDrops) if (o.node == f[3]) d = &o;
            std::string id(f.size() == 9 ? f[4] : std::string_view{}); for (auto& c : id) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');   // F1
            ThrowVelocity tv; bool ok = d && d->thrown && d->velocities.size() < 8 && !id.empty() && id.size() <= 64;
            if (ok) for (const auto& x : d->velocities) ok &= x.clip != id;
            for (int i = 0; i < 3 && ok; ++i) { double x = 0; ok &= hazeGunTable::number(f[5 + i], -3000, 3000, x); tv.v[static_cast<std::size_t>(i)] = static_cast<float>(x); }
            { double x = 0; ok = ok && hazeGunTable::number(f[8], 0, 40, x); tv.spin = static_cast<float>(x); }
            if (!ok) { reject("MAGTHROWV invalid (MAGTHROW line of that node above, clip id once, vx vy vz -3000..3000, spin 0..40, at most 8 per node)"); continue; }
            tv.clip = std::move(id); d->velocities.push_back(std::move(tv));
        } else if (f[0] == "MAGHAND") {   // R03; a REPLACE gun may use it
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() == 11 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            HandSeat s; int id = 0; bool ok = g && hazeGunTable::integer(f[3], 1, 99, id);
            for (int i = 0; i < 3 && ok; ++i) { double x = 0; ok &= hazeGunTable::number(f[4 + i], -200, 200, x); s.t[i] = static_cast<float>(x); }
            double n2 = 0; for (int i = 0; i < 4 && ok; ++i) { double x = 0; ok &= hazeGunTable::number(f[7 + i], -1, 1, x); s.q[i] = static_cast<float>(x); n2 += x * x; }
            ok = ok && n2 > .98 && n2 < 1.02;   // a unit quaternion (written to 4+ decimals)
            if (ok) { const float n = static_cast<float>(std::sqrt(n2)); for (auto& c : s.q) c /= n; for (const auto& e : g->handSeats) ok &= e.id != static_cast<unsigned>(id); }
            if (!ok || g->handSeats.size() >= 99) { reject("MAGHAND invalid (GUN above, seat 1-99, |t| <= 200, unit quaternion x y z w, once per seat)"); continue; }   // 32 -> 99
            s.id = static_cast<unsigned>(id); g->handSeats.push_back(s);
        } else if (f[0] == "SHOTVISUAL" || f[0] == "SOUND" || f[0] == "CUE" || f[0] == "CUESTOP" || f[0] == "CUELOOP" || f[0] == "AIMLOCK") {   // -08; a REPLACE gun may use them
            unsigned local = 0; Gun* g = nullptr;
            if (f.size() >= 4 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject("SHOTVISUAL / SOUND / CUE / CUESTOP / CUELOOP / AIMLOCK names no GUN defined above in this file"); continue; }
            auto ref = [&](std::string_view p, std::string_view id, SoundRef& out) {
                return pluginName(p) && hazeGunTable::local(id, out.local) && out.local <= 0xFFFFFF && (out.plugin = std::string(p), true); };
            if (f[0] == "AIMLOCK") {
                const unsigned views = f.size() == 5 ? (f[4] == "fp" ? 1u : f[4] == "tp" ? 2u : f[4] == "both" ? 3u : 0u) : 0u;
                if (f.size() != 5 || f[3] != "off" || !views || g->aimLockOff) { reject("AIMLOCK invalid (off|fp|tp|both, once)"); continue; }
                g->aimLockOff = views;
            } else if (f[0] == "SHOTVISUAL") {
                if (f.size() != 4 || (f[3] != "pack" && f[3] != "haze")) { reject("SHOTVISUAL invalid (pack|haze)"); continue; }
                g->packShotVisual = f[3] == "pack";
            } else if (f[0] == "SOUND" && (f[3] == "fire" || f[3] == "silent")) {
                SoundPair s; auto& slot = f[3] == "fire" ? g->fireSound : g->silentSound;
                if (f.size() != 8 || slot || !ref(f[4], f[5], s.twoD) || !ref(f[6], f[7], s.threeD)) { reject("SOUND fire|silent invalid (2D plugin / id, 3D plugin / id, once)"); continue; }
                slot = std::move(s);
            } else if (f[0] == "SOUND" && f[3] == "common") {
                unsigned bits = 0; bool ok = f.size() == 5 && !g->commonOff;
                for (std::string_view h = ok ? f[4] : std::string_view(); ok;) { const auto c = h.find(','); const auto n = h.substr(0, c); unsigned b = 0;
                    for (const auto& [name, bit] : common::names) if (name == n) b = bit;
                    ok = b && !(bits & b); bits |= b;
                    if (c == std::string_view::npos) break; h.remove_prefix(c + 1); }
                if (!ok || !bits) { reject("SOUND common invalid (reload cycle magout magin charge insert dry, each once, once per gun)"); continue; }
                g->commonOff = bits;
            } else if (f[0] == "CUE" || f[0] == "CUESTOP" || f[0] == "CUELOOP") {
                Cue c; double t = 0; const bool loop = f[0] == "CUELOOP";   // CUELOOP has no time
                const std::size_t s = loop ? 5 : 6;
                std::string low; if (f.size() > 4) for (char ch : f[4]) low += ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
                bool ok = f.size() == (loop ? 7u : 8u) && (f[3] == "3p" || f[3] == "1p") && !f[4].empty() && f[4].size() <= 64 &&
                    (loop || hazeGunTable::number(f[5], 0, 60, t)) && ref(f[s], f[s + 1], c.sound) && g->cues.size() < maxCues;
                if (ok && loop) for (const auto& o : g->cues) ok &= !(o.kind == cueLoop && o.first == (f[3] == "1p") && o.clip == low);
                if (!ok) { reject(loop ? "CUELOOP invalid (3p|1p, clip id, sound plugin / id, once per clip and view, at most 1024 cue lines per gun)"
                                       : "CUE / CUESTOP invalid (3p|1p, clip id, time 0-60 s, sound plugin / id, at most 1024 per gun)"); continue; }
                c.first = f[3] == "1p"; c.time = static_cast<float>(t); c.kind = loop ? cueLoop : f[0] == "CUESTOP" ? cueStop : cuePlay;
                for (char ch : f[4]) c.clip += ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;   // PartMotion clip ids are lower case
                g->cues.push_back(std::move(c));
            } else { reject("SOUND kind unknown (fire|silent|common)"); continue; }
        } else if (f[0] == "FEED") {   // P4a
            unsigned local = 0; Gun* g = nullptr;
            if ((f.size() == 4 || f.size() == 5) && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            int slots = 0;
            if (!g || f[3] != "tube" || g->tubeFeed || (f.size() == 5 && !hazeGunTable::integer(f[4], 1, 16, slots))) { reject("FEED invalid (GUN above, tube, slots 1-16, once)"); continue; }
            g->tubeFeed = true; g->feedSlots = slots;
        } else if (f[0] == "POSE") {
            unsigned local = 0; Gun* g = nullptr;
            if ((f.size() == 4 || f.size() == 5) && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (f.size() > 3 && f[3] == "sneakmove") {   // (user): opt out of the core sneak-move hip pose
                if (!g || f.size() != 5 || f[4] != "own" || g->sneakMoveOwn) { reject("POSE sneakmove invalid (GUN above, own, once)"); continue; }
                g->sneakMoveOwn = true; continue;
            }
            const std::string_view view = f.size() == 5 ? std::string_view(f[4]) : std::string_view("fp");   // default first person
            const unsigned views = view == "fp" ? 1u : view == "tp" ? 2u : view == "both" ? 3u : 0u;
            if (!g || f[3] != "ready" || g->readyIdle || !views) { reject("POSE invalid (GUN above, ready[|fp|tp|both], once)"); continue; }
            g->readyIdle = true; g->readyViews = views;
        } else if (f[0] == "PHASE" && f.size() > 3 && f[3] == "clipload") {   // (Mosin request)
            unsigned local = 0; Gun* g = nullptr; int value = 0, count = 0;
            if (f.size() == 6 && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g || g->clipLoadPhase || !hazeGunTable::integer(f[4], 20, 99, value) || !hazeGunTable::integer(f[5], 1, 16, count)) {
                reject("PHASE clipload invalid (GUN or REPLACE above, value 20-99, rounds 1-16, once)"); continue; }
            g->clipLoadPhase = value; g->clipLoadCount = count;
        } else if (f[0] == "PHASE") {
            unsigned local = 0; Gun* g = nullptr; int value = 0;
            // (v14 A2): an optional 6th field "always" - the afterload action follows every tube load that inserted a round
            const bool always = f.size() == 6 && f[5] == "always";
            if ((f.size() == 5 || always) && hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g || f[3] != "afterload" || g->afterLoadPhase || !hazeGunTable::integer(f[4], 20, 99, value)) { reject("PHASE invalid (GUN above, afterload, value 20-99, optional always, once)"); continue; }
            g->afterLoadPhase = value; g->afterLoadAlways = always;
        } else if (f[0] == "SHOP" || f[0] == "MODS" || f[0] == "VISUAL") {   // P2
            const bool shop = f[0] == "SHOP"; unsigned local = 0;
            if (f.size() != (shop ? 6u : 4u)) { reject(shop ? "SHOP needs 6 fields" : "MODS / VISUAL needs 4 fields"); continue; }
            Gun* g = nullptr;
            if (hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject("SHOP / MODS / VISUAL names no GUN defined above in this file"); continue; }
            if (g->replace) { reject("SHOP / MODS / VISUAL: a REPLACE gun keeps the core gun's shop, parts and visuals rules"); continue; }
            if (shop) {
                Shop s; int tier = 0, gift = 0;
                if (g->shop) { reject("duplicate SHOP"); continue; }
                if (!hazeGunTable::integer(f[3], 0, 1000000, s.price) || !hazeGunTable::integer(f[4], 1, 3, tier) || !hazeGunTable::integer(f[5], 0, 1, gift)) { reject("SHOP value out of range"); continue; }
                if (gift && tier != 1) { reject("SHOP gift needs tier 1"); continue; }
                s.tier = static_cast<unsigned>(tier); s.gift = gift != 0; g->shop = s;
            } else {
                bool& flag = f[0] == "MODS" ? g->baseMods : g->baseVisual;
                if (f[3] != "base") { reject("MODS / VISUAL value unknown (base)"); continue; }
                if (flag) { reject("duplicate MODS / VISUAL"); continue; }
                flag = true;
            }
        } else if (f[0] == "CHAMBER" || f[0] == "CLIP" || f[0] == "MUZZLE" || f[0] == "FALLOFF" || f[0] == "MAGAZINE" || f[0] == "MAGPIECE") {   // P3
            const std::string_view kind = f[0];
            const std::size_t need = kind == "CHAMBER" ? 5 : kind == "CLIP" ? 8 : kind == "MUZZLE" ? 6 : kind == "FALLOFF" ? 6 : kind == "MAGAZINE" ? 17 : 8;
            if (f.size() != need) { reject("P3 record has the wrong number of fields"); continue; }
            unsigned local = 0; Gun* g = nullptr;
            if (hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject("P3 record names no GUN defined above in this file"); continue; }
            if (g->replace && kind == "FALLOFF") { reject("FALLOFF: a REPLACE gun keeps the core gun's"); continue; }
            if (kind == "CHAMBER") {
                Chamber c; c.closed = f[3] == "closed";
                if (!c.closed && f[3] != "open") { reject("CHAMBER bolt unknown (closed / open)"); continue; }
                if (f[4] == "none") c.action = Action::none; else if (f[4] == "handle") c.action = Action::handle; else if (f[4] == "slide") c.action = Action::slide;
                else if (f[4] == "bolt") c.action = Action::bolt; else if (f[4] == "shotgun") c.action = Action::shotgun;
                else { reject("CHAMBER action unknown"); continue; }
                if (g->chamber) { reject("duplicate CHAMBER"); continue; }
                g->chamber = c;
            } else if (kind == "CLIP") {
                const bool tac = f[3] == "tactical";
                if (!tac && f[3] != "charge" && f[3] != "insert_empty" && f[3] != "insert_tactical") { reject("CLIP kind unknown (tactical / charge / insert_empty / insert_tactical)"); continue; }
                std::array<std::array<double, 2>, 2> v{}; bool ok = true;
                for (int i = 0; i < 4; ++i) ok &= hazeGunTable::number(f[4 + i], .1, 10, v[i / 2][i % 2]);
                if (!ok) { reject("CLIP length out of range"); continue; }
                auto& slot = tac ? g->tacticalClip : f[3] == "charge" ? g->chargeClip : f[3] == "insert_empty" ? g->insertEmptyClip : g->insertTacticalClip;
                if (slot) { reject("duplicate CLIP"); continue; }
                slot = v;
            } else if (kind == "MUZZLE") {
                std::array<float, 3> p{}; bool ok = true;
                for (int i = 0; i < 3; ++i) { double x = 0; ok &= hazeGunTable::number(f[3 + i], -500, 500, x); p[i] = static_cast<float>(x); }
                if (!ok) { reject("MUZZLE value out of range"); continue; }
                if (g->muzzle) { reject("duplicate MUZZLE"); continue; }
                g->muzzle = p;
            } else if (kind == "FALLOFF") {
                Falloff fo;
                if (!hazeGunTable::number(f[3], 0, 100000, fo.start) || !hazeGunTable::number(f[4], 0, 100000, fo.end) || !hazeGunTable::number(f[5], 0, 1, fo.minimum) || fo.end <= fo.start) { reject("FALLOFF value out of range"); continue; }
                if (g->falloff) { reject("duplicate FALLOFF"); continue; }
                g->falloff = fo;
            } else if (kind == "MAGAZINE") {
                Magazine m; int piece = 0; bool ok = !f[3].empty() && f[3].size() < 260 && hazeGunTable::integer(f[4], 0, 7, piece);
                for (int i = 0; i < 12 && ok; ++i) { double x = 0; ok &= hazeGunTable::number(f[5 + i], -1000, 1000, x); m.drop[i] = static_cast<float>(x); }
                if (!ok) { reject("MAGAZINE value invalid"); continue; }
                if (g->magazine) { reject("duplicate MAGAZINE"); continue; }
                m.donor = std::string(f[3]); m.piece = static_cast<unsigned>(piece); g->magazine = std::move(m);
            } else {
                int v = 0, tr = 0;
                if (!g->magazine) { reject("MAGPIECE needs a MAGAZINE above"); continue; }
                if (g->magazine->pieces.size() >= 8) { reject("more than 8 MAGPIECE"); continue; }
                if (f[3].empty() || f[3].size() > 100 || f[6].size() > 100 || f[7].size() > 100 || !hazeGunTable::integer(f[4], 1, 65535, v) || !hazeGunTable::integer(f[5], 1, 1000000, tr)) { reject("MAGPIECE value invalid"); continue; }
                g->magazine->pieces.push_back({std::string(f[3]), std::string(f[6]), std::string(f[7]), static_cast<unsigned>(v), static_cast<unsigned>(tr)});
            }
        } else if (f[0] == "MODSLOT" || f[0] == "MODKIND") {   // P5a-2 group records
            const bool slot = f[0] == "MODSLOT";
            if (f.size() != (slot ? 8u : 7u)) { reject(slot ? "MODSLOT needs 8 fields" : "MODKIND needs 7 fields"); continue; }
            if (f[1].empty() || f[1].size() > 64 || f[2].empty() || f[2].size() > 64 || f[3].empty() || f[3].size() > 100) { reject("MODSLOT / MODKIND name invalid"); continue; }
            auto& grp = groupOf(f[1]);
            if (slot) {
                ExtPosition p; p.id = std::string(f[2]); p.name = std::string(f[3]); p.list = std::string(f[4]); p.kitPlugin = std::string(f[5]);
                if (p.list.empty() || !pluginName(f[5]) || !hazeGunTable::local(f[6], p.kitLocal) || p.kitLocal > 0xFFFFFF) { reject("MODSLOT list or kit invalid"); continue; }
                bool hidesOk = true;
                for (std::string_view h = f[7]; !h.empty();) { const auto c = h.find(','); auto n = h.substr(0, c);
                    if (n.empty() || n.size() > 64 || p.hides.size() >= 16) { hidesOk = false; break; } p.hides.emplace_back(n); if (c == std::string_view::npos) break; h.remove_prefix(c + 1); }
                if (!hidesOk) { reject("MODSLOT hide names invalid"); continue; }
                bool dup = false; for (const auto& o : grp.positions) dup |= o.id == p.id;
                if (dup || grp.positions.size() >= maxExtPositions) { reject("MODSLOT duplicate or too many positions"); continue; }
                grp.positions.push_back(std::move(p));
            } else {
                hazeMods::Effect e;
                if (!effectOf(f[4], f[5], f[6], e)) { reject("MODKIND field / op / value invalid"); continue; }
                grp.kinds.push_back({std::string(f[2]), std::string(f[3]), e});
            }
        } else if (f[0] == "MODSTYLE" || f[0] == "MODLOOK" || f[0] == "MODVALUE" || f[0] == "MODANCHOR" || f[0] == "MODSWAP" || f[0] == "MODGLOBAL" || f[0] == "MODFOLLOW" || f[0] == "MODSTATEVALUE" || f[0] == "MODTIERVALUE" || f[0] == "MODSTATEDEFAULT") {   // P5a-2..P5d; 
            const std::size_t need = f[0] == "MODSTATEDEFAULT" ? 6 : f[0] == "MODSTATEVALUE" ? 10 : f[0] == "MODTIERVALUE" ? 9 : f[0] == "MODSTYLE" || f[0] == "MODFOLLOW" ? 5 : f[0] == "MODLOOK" ? 11 : f[0] == "MODANCHOR" ? (f.size() > 5 && (f[5] == "place" || f[5] == "oar" || f[5] == "eyeref" || f[5] == "eyedistance" || f[5] == "hide") ? 7 : f.size() > 5 && f[5] == "sightline" ? 8 : f.size() > 5 && f[5] == "altsight" ? 11 :
                f.size() > 5 && f[5] == "magazine" ? 20 : f.size() > 5 && f[5] == "magpiece" ? 11 : f.size() > 5 && (f[5] == "maghand" || f[5] == "flashlight") ? 10 :
                f.size() > 5 && f[5] == "laser" ? (f.size() == 9 ? 9 : 8) : f.size() > 5 && f[5] == "laserbeam" ? 11 : f.size() > 5 && f[5] == "flashtube" ? 8 : 9) : f[0] == "MODSWAP" ? 9 : f[0] == "MODGLOBAL" ? 6 : 8;
            if (f.size() != need) { reject("MODSTYLE / MODLOOK / MODVALUE has the wrong number of fields"); continue; }
            unsigned local = 0; Gun* g = nullptr;
            if (hazeGunTable::local(f[2], local)) for (auto& o : r.guns) if (sameForm(o, f[1], local)) g = &o;
            if (!g) { reject("MODSTYLE / MODLOOK / MODVALUE names no GUN defined above in this file"); continue; }
            if (f[0] == "MODSTYLE") {
                if (f[3] != "fo4" || f[4].empty()) { reject("MODSTYLE unknown (fo4|<group>)"); continue; }
                if (g->ext) { reject("duplicate MODSTYLE"); continue; }
                g->ext = ModExt{std::string(f[4]), {}, {}};
            } else if (!g->ext) { reject("MODLOOK / MODVALUE needs MODSTYLE above"); continue; }
            else if (f[0] == "MODLOOK") {
                ExtLook l; l.list = std::string(f[3]); l.id = std::string(f[4]); l.name = std::string(f[5]); l.kind = std::string(f[6]);
                l.nif = std::string(f[7]); l.parentPosition = std::string(f[8]); l.parentNode = std::string(f[9]); l.description = std::string(f[10]);
                if (l.list.empty() || l.id.empty() || l.id.size() > 64 || l.name.empty() || l.name.size() > 100 || l.description.size() > 300) { reject("MODLOOK value invalid"); continue; }
                bool dup = false; for (const auto& o : g->ext->looks) dup |= o.list == l.list && o.id == l.id;
                if (dup || g->ext->looks.size() >= maxExtLooks) { reject("MODLOOK duplicate or too many looks"); continue; }
                g->ext->looks.push_back(std::move(l));
            } else if (f[0] == "MODFOLLOW") {   // the position is checked once the group is known
                ExtFollow x; x.position = std::string(f[3]); bool ok = !x.position.empty() && x.position != "-" && g->ext->follows.size() < 16;
                for (std::string_view h = f[4]; ok;) { const auto c = h.find(','); const auto n = h.substr(0, c);
                    ok = !n.empty() && n.size() <= 64 && x.names.size() < 16;
                    for (const auto& o : g->ext->follows) for (const auto& m : o.names) ok &= m != n;
                    for (const auto& m : x.names) ok &= m != n;
                    if (ok) x.names.emplace_back(n);
                    if (c == std::string_view::npos) break; h.remove_prefix(c + 1); }
                if (!ok || x.names.empty()) { reject("MODFOLLOW invalid (position, 1-16 names, each name once per gun, at most 16 lines)"); continue; }
                g->ext->follows.push_back(std::move(x));
            } else if (f[0] == "MODGLOBAL") {
                ExtGlobal x; x.position = std::string(f[3]); x.plugin = std::string(f[4]);
                bool ok = !x.position.empty() && pluginName(f[4]) && hazeGunTable::local(f[5], x.local) && x.local <= 0xFFFFFF && g->ext->globals.size() < 8;
                ok = ok && samePlugin(f[4], g->replace ? std::string_view(g->resource) : std::string_view(g->plugin));   // own plugin only
                for (const auto& o : g->ext->globals) ok &= o.position != x.position;
                if (!ok) { reject("MODGLOBAL invalid (position, glob plugin / id, once per position, at most 8)"); continue; }
                g->ext->globals.push_back(std::move(x));
            } else if (f[0] == "MODSWAP") {
                ExtLook* look = nullptr; for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
                TextureSwap s; s.original = textureKey(f[5]); s.diffuse = std::string(f[6]); s.normal = f[7] == "-" ? std::string() : std::string(f[7]);
                double gl = 0; bool ok = look && !s.original.empty() && !s.diffuse.empty() && f[5].size() < 260 && f[6].size() < 260 && f[7].size() < 260;
                if (ok && f[8] != "-") { ok = hazeGunTable::number(f[8], 0, 1000, gl); s.glossiness = static_cast<float>(gl); }
                if (ok) for (const auto& o : look->swaps) ok &= o.original != s.original;
                if (!ok || look->swaps.size() >= 256) { reject("MODSWAP invalid (look above, textures, glossiness, once per original)"); continue; }
                look->swaps.push_back(std::move(s));
            } else if (f[0] == "MODANCHOR") {
                ExtLook* look = nullptr; for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
                if (f[5] == "magazine" || f[5] == "magpiece") {   // the look's own magazine
                    if (!look) { reject("MODANCHOR magazine names no MODLOOK above"); continue; }
                    if (f[5] == "magazine") {
                        Magazine m; int piece = 0; bool ok = !look->magazine && !f[6].empty() && f[6].size() < 260 && hazeGunTable::integer(f[7], 0, 7, piece);
                        for (int i = 0; i < 12 && ok; ++i) { double x = 0; ok &= hazeGunTable::number(f[8 + i], -1000, 1000, x); m.drop[i] = static_cast<float>(x); }
                        if (!ok) { reject("MODANCHOR magazine invalid (once per look, donor, piece 0-7, 12 numbers)"); continue; }
                        m.donor = std::string(f[6]); m.piece = static_cast<unsigned>(piece); look->magazine = std::make_shared<Magazine>(std::move(m));
                    } else {
                        int v = 0, tr = 0;
                        if (!look->magazine || look->magazine->pieces.size() >= 8 || f[6].empty() || f[6].size() > 100 || f[9].size() > 100 || f[10].size() > 100 ||
                            !hazeGunTable::integer(f[7], 1, 65535, v) || !hazeGunTable::integer(f[8], 1, 1000000, tr)) { reject("MODANCHOR magpiece invalid (magazine above, at most 8)"); continue; }
                        look->magazine->pieces.push_back({std::string(f[6]), std::string(f[9]), std::string(f[10]), static_cast<unsigned>(v), static_cast<unsigned>(tr)});
                    }
                    continue;
                }
                if (f[5] == "hide") {
                    std::vector<std::string> names; std::string_view h = f[6]; bool ok = look && look->hideNodes.empty() && !h.empty();
                    while (ok) { const auto c = h.find(','); const auto n = h.substr(0, c);
                        if (n.empty() || n.size() > 64 || names.size() >= 32) { ok = false; break; }   // 32 (was 16)
                        for (const auto& o : names) ok &= o != n;
                        names.emplace_back(n); if (c == std::string_view::npos) break; h.remove_prefix(c + 1); }
                    if (!ok) { reject("MODANCHOR hide invalid (look above, 1-32 node / shape names, once per look)"); continue; }
                    look->hideNodes = std::move(names); continue;
                }
                if (f[5] == "fold") {   // bipod / stock open-fold state
                    Fold x; bool ok = look && !look->fold && (f[6] == "bipod" || f[6] == "stock" || f[6] == "sight");   // sight
                    auto names = [](std::string_view h, std::vector<std::string>& out) {
                        if (h == "-") return true;
                        for (;;) { const auto c = h.find(','); const auto n = h.substr(0, c);
                            if (n.empty() || n.size() > 64 || out.size() >= 16) return false;
                            for (const auto& o : out) if (o == n) return false;
                            out.emplace_back(n); if (c == std::string_view::npos) break; h.remove_prefix(c + 1); }
                        return true; };
                    ok = ok && names(f[7], x.openHides) && names(f[8], x.foldedHides);
                    if (!ok) { reject("MODANCHOR fold invalid (look above, bipod|stock|sight, hidden while open / while folded: 0-16 names or -, once per look)"); continue; }
                    x.kind = f[6] == "stock" ? 1u : f[6] == "sight" ? foldSight : 0u; look->fold = std::move(x); continue;
                }
                if (f[5] == "maghand") {   // R03
                    SeatOffset o; int id = 0; bool ok = look && hazeGunTable::integer(f[6], 1, 99, id);
                    for (int i = 0; i < 3 && ok; ++i) { double x = 0; ok &= hazeGunTable::number(f[7 + i], -50, 50, x); o.d[i] = static_cast<float>(x); }
                    if (ok) for (const auto& e : look->seatOffsets) ok &= e.id != static_cast<unsigned>(id);
                    if (!ok || look->seatOffsets.size() >= 99) { reject("MODANCHOR maghand invalid (look above, seat 1-99, |d| <= 50, once per seat)"); continue; }
                    o.id = static_cast<unsigned>(id); look->seatOffsets.push_back(o); continue;
                }
                if (f[5] == "laserbeam") {
                    auto triple = [](std::string_view h, std::array<float, 3>& out, double lo, double hi) {
                        for (int i = 0; i < 3; ++i) {
                            const auto k = h.find(','); if ((i < 2) == (k == std::string_view::npos)) return false;
                            double x = 0; if (!hazeGunTable::number(i < 2 ? h.substr(0, k) : h, lo, hi, x)) return false;
                            out[static_cast<std::size_t>(i)] = static_cast<float>(x); if (i < 2) h.remove_prefix(k + 1);
                        }
                        return true; };
                    LaserAim a; double len = 0;
                    bool ok = look && look->laser && look->laserAims.size() < 4 && !f[6].empty() && f[6].size() <= 64 && triple(f[7], a.start, -10000, 10000) &&
                              triple(f[8], a.axis, -1000, 1000) && hazeGunTable::number(f[9], 1, 100000, len) && !f[10].empty() && f[10].size() <= 64;
                    if (ok) { const float n = std::sqrt(a.axis[0] * a.axis[0] + a.axis[1] * a.axis[1] + a.axis[2] * a.axis[2]); ok = n > .5f; if (ok) for (auto& c : a.axis) c /= n; }
                    bool listed = false; if (ok) for (const auto& b : look->laserBeams) listed |= b == f[6];
                    ok = ok && listed; if (ok) for (const auto& o : look->laserAims) ok &= o.shape != f[6];
                    if (!ok) { reject("MODANCHOR laserbeam invalid (laser line of the look above, a listed beam shape once, start x,y,z, axis x,y,z, length 1-100000, dot shape or -, at most 4)"); continue; }
                    a.shape = std::string(f[6]); a.length = static_cast<float>(len); a.dot = f[10] == "-" ? std::string() : std::string(f[10]);
                    look->laserAims.push_back(std::move(a)); continue;
                }
                if (f[5] == "laser") {
                    std::vector<std::string> beams, hides;
                    auto names = [](std::string_view h, std::vector<std::string>& out) {
                        if (h == "-") return true;
                        for (;;) { const auto c = h.find(','); const auto n = h.substr(0, c);
                            if (n.empty() || n.size() > 64 || out.size() >= 16) return false;
                            for (const auto& o : out) if (o == n) return false;
                            out.emplace_back(n); if (c == std::string_view::npos) break; h.remove_prefix(c + 1); }
                        return true; };
                    std::optional<std::array<float, 3>> colour;
                    if (f.size() == 9) {   // the dot colour r,g,b in 0..1
                        std::array<float, 3> c{}; std::string_view h = f[8]; bool ok = true;
                        for (int i = 0; i < 3 && ok; ++i) {
                            const auto k = h.find(','); const auto part = i < 2 ? h.substr(0, k) : h;
                            if (i < 2 && k == std::string_view::npos) { ok = false; break; }
                            double x = 0; ok = hazeGunTable::number(part, 0, 1, x); c[i] = static_cast<float>(x);
                            if (i < 2) h.remove_prefix(k + 1);
                        }
                        if (!ok) { reject("MODANCHOR laser colour invalid (r,g,b, each 0..1)"); continue; }
                        colour = c;
                    }
                    if (!look || look->laser || f[6] == "-" || !names(f[6], beams) || !names(f[7], hides) || beams.empty()) {
                        reject("MODANCHOR laser invalid (look above, 1-16 beam shapes, 0-16 hide shapes or -, once)"); continue; }
                    look->laser = true; look->laserBeams = std::move(beams); look->laserHides = std::move(hides); look->laserColor = colour; continue;
                }
                if (f[5] == "flashtube") {   // the invisible tube that makes the beam round
                    double depth = 0;
                    if (!look || !look->flashlight || !look->flashlight->tube.empty() || f[6].empty() || f[6].size() > 260 || !hazeGunTable::number(f[7], 0, 100, depth)) {
                        reject("MODANCHOR flashtube invalid (flashlight line of the look above, nif, depth 0-100, once)"); continue; }
                    look->flashlight->tube = std::string(f[6]); look->flashlight->tubeDepth = static_cast<float>(depth); continue;
                }
                if (f[5] == "flashlight") {
                    Flashlight x; bool ok = look && !look->flashlight;
                    auto triple = [](std::string_view s, std::array<float, 3>& v, double limit) {
                        for (int i = 0; i < 3; ++i) { const auto c = s.find(','); double d = 0;
                            if ((i < 2) == (c == std::string_view::npos) || !hazeGunTable::number(s.substr(0, c), -limit, limit, d)) return false;
                            v[static_cast<std::size_t>(i)] = static_cast<float>(d); if (c != std::string_view::npos) s.remove_prefix(c + 1); }
                        return true; };
                    ok = ok && triple(f[6], x.lens, 500) && triple(f[7], x.direction, 1000) && pluginName(f[8]) && hazeGunTable::local(f[9], x.local) && x.local && x.local <= 0xFFFFFF;
                    const float len = std::sqrt(x.direction[0] * x.direction[0] + x.direction[1] * x.direction[1] + x.direction[2] * x.direction[2]);
                    if (!ok || !(len >= .5f)) { reject("MODANCHOR flashlight invalid (look above, lens x,y,z, direction x,y,z (length >= 0.5), LIGH plugin, 0xLIGH, once)"); continue; }
                    for (auto& d : x.direction) d /= len;
                    x.plugin = std::string(f[8]); look->flashlight = std::move(x); continue;
                }
                if (f[5] == "flashglow") {   // the lens shapes that glow while this look's flashlight is on
                    std::vector<std::string> shapes; bool ok = look && look->glowShapes.empty() && f[6] != "-";
                    for (std::string_view h = f[6]; ok;) { const auto c = h.find(','); const auto n = h.substr(0, c);
                        ok = !n.empty() && n.size() <= 64 && shapes.size() < 16 && std::find(shapes.begin(), shapes.end(), n) == shapes.end();
                        if (ok) shapes.emplace_back(n); if (c == std::string_view::npos) break; h.remove_prefix(c + 1); }
                    std::optional<std::array<float, 3>> colour;
                    if (ok && f[7] != "-") { std::array<float, 3> c{}; std::string_view h = f[7];
                        for (int i = 0; i < 3 && ok; ++i) { const auto k = h.find(','); const auto part = i < 2 ? h.substr(0, k) : h;
                            if (i < 2 && k == std::string_view::npos) { ok = false; break; }
                            double x = 0; ok = hazeGunTable::number(part, 0, 1, x); c[static_cast<std::size_t>(i)] = static_cast<float>(x);
                            if (i < 2) h.remove_prefix(k + 1); }
                        colour = c; }
                    double mult = 50; if (ok && f[8] != "-") ok = hazeGunTable::number(f[8], 0.1, 200, mult);
                    if (!ok) { reject("MODANCHOR flashglow invalid (look above, 1-16 shapes, r,g,b 0..1 or -, multiplier 0.1-200 or -, once per look)"); continue; }
                    look->glowShapes = std::move(shapes); look->glowColor = colour; look->glowMult = static_cast<float>(mult); continue;
                }
                if (f[5] == "eyeref") {   // which point of the look's sight line the eye relief holds in front of the eye
                    if (!look || look->eyeRef >= 0 || (f[6] != "rear" && f[6] != "front")) { reject("MODANCHOR eyeref invalid (look above, rear|front, once)"); continue; }
                    look->eyeRef = f[6] == "front" ? 1 : 0; continue;
                }
                if (f[5] == "eyedistance") {   // this look's own eye relief distance (else the MCM one)
                    double v = 0;
                    if (!look || look->eyeDistance > 0.f || !hazeGunTable::number(f[6], 3, 40, v)) { reject("MODANCHOR eyedistance invalid (look above, 3-40, once)"); continue; }
                    look->eyeDistance = static_cast<float>(v); continue;
                }
                if (f[5] == "sightline") {
                    std::array<float, 6> v{}; const bool ok = look && !look->sightline && sightPoints(f[6], f[7], v);
                    if (!ok) { reject("MODANCHOR sightline invalid (look above, rear x,y,z, front x,y,z, length >= 1, <= 10 deg from +Y, once)"); continue; }
                    look->sightline = v; continue;
                }
                if (f[5] == "altsight") {   // the look's second sight
                    AltSight x{}; double z = 0, e = 0; int o = 0;
                    const bool ok = look && !look->alt && sightPoints(f[6], f[7], x.line) && hazeGunTable::number(f[8], 1, 20, z) &&
                        (f[9] == "-" || hazeGunTable::integer(f[9], 1, 1000000, o)) && (f[10] == "-" || hazeGunTable::number(f[10], 3, 40, e));
                    if (!ok) { reject("MODANCHOR altsight invalid (look above, rear x,y,z, front x,y,z (sightline rules), zoom 1-20, oar 1-1000000|-, eyedistance 3-40|-, once)"); continue; }
                    x.zoom = static_cast<float>(z); x.oar = o; x.eyeDistance = static_cast<float>(e); look->alt = x; continue;
                }
                if (f[5] == "oar") {
                    int v = 0;
                    if (!look || !hazeGunTable::integer(f[6], 1, 1000000, v) || look->oar) { reject("MODANCHOR oar invalid (look above, value 1-1000000, once)"); continue; }
                    look->oar = v; continue;
                }
                if (f[5] == "place") {
                    std::array<float, 13> v{}; std::size_t n = 0; bool good = true;
                    for (std::string_view s = f[6]; good;) { const auto c = s.find(','); double x = 0;
                        good = n < v.size() && hazeGunTable::number(s.substr(0, c), -10000, 10000, x); if (good) v[n++] = static_cast<float>(x);
                        if (c == std::string_view::npos) break; s.remove_prefix(c + 1); }
                    if (!look || !good || n != v.size() || !(v[12] > 0) || look->place) { reject("MODANCHOR place invalid (look above, 13 numbers, scale > 0, once)"); continue; }
                    look->place = v; continue;
                }
                std::array<float, 3> p{}; const bool shift = f[5] == "shift"; bool ok = f[5] == "muzzle" || shift;   // shift
                for (int i = 0; i < 3 && ok; ++i) { double x = 0; ok &= hazeGunTable::number(f[6 + i], -500, 500, x); p[i] = static_cast<float>(x); }
                if (!look || !ok || (shift ? look->shift.has_value() : look->muzzle.has_value())) { reject("MODANCHOR invalid (look above, muzzle|shift|x|y|z, once)"); continue; }
                (shift ? look->shift : look->muzzle) = p;
            } else if (f[0] == "MODSTATEDEFAULT") {   // the state a look with MODANCHOR fold starts in
                ExtLook* look = nullptr; for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
                if (!look || !look->fold || look->fold->startFolded || (f[5] != "open" && f[5] != "folded")) { reject("MODSTATEDEFAULT invalid (look with MODANCHOR fold above, open|folded, once per look)"); continue; }
                look->fold->startFolded = f[5] == "folded";
            } else if (f[0] == "MODSTATEVALUE") {   // a state effect of a look with MODANCHOR fold
                ExtLook* look = nullptr; for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
                const auto field = hazeMods::fieldFrom(f[7]);
                FoldEffect x; const bool ok = look && look->fold && look->fold->effects.size() < 16 && (f[5] == "open" || f[5] == "folded") &&
                    (f[6] == "always" || f[6] == "crouch_still" || f[6] == "not_crouch_still") && field && !hazeMods::instanceField(*field) && effectOf(f[7], f[8], f[9], x.effect);
                if (!ok) { reject("MODSTATEVALUE invalid (look with MODANCHOR fold above, open|folded, always|crouch_still|not_crouch_still, field / op / value, at most 16 per look)"); continue; }
                x.folded = f[5] == "folded"; x.crouchStill = f[6] == "crouch_still"; x.notCrouchStill = f[6] == "not_crouch_still"; look->fold->effects.push_back(x);
            } else if (f[0] == "MODTIERVALUE") {   // a look's own pct at one absolute tier
                ExtLook* look = nullptr; for (auto& o : g->ext->looks) if (o.list == f[3] && o.id == f[4]) look = &o;
                const auto field = hazeMods::fieldFrom(f[6]); int tier = 0; TierEffect x;
                bool ok = look && look->tierEffects.size() < 16 && hazeGunTable::integer(f[5], 1, 3, tier) && field && !hazeMods::instanceField(*field) &&
                    f[7] == "pct" && effectOf(f[6], f[7], f[8], x.effect);
                if (ok) for (const auto& o : look->tierEffects) ok &= !(o.tier == tier && o.effect.field == x.effect.field);
                if (!ok) { reject("MODTIERVALUE invalid (look above, tier 1-3, a pct field (not an instance field), pct, value, once per tier and field, at most 16 per look)"); continue; }
                x.tier = static_cast<std::uint8_t>(tier); look->tierEffects.push_back(x);
            } else {
                hazeMods::Effect e; bool found = false;
                for (const auto& o : g->ext->looks) found |= o.list == f[3] && o.id == f[4];
                if (!found) { reject("MODVALUE names no MODLOOK above"); continue; }
                if (!effectOf(f[5], f[6], f[7], e)) { reject("MODVALUE field / op / value invalid"); continue; }
                g->extExceptions.push_back({std::string(f[3]), std::string(f[4]), e});
            }
        } else if (f[0] == "PACK") reject("PACK appears twice");
        else if (f[0] == "WEAPONREST") {}   // read by WeaponRest.h (its own checks and log), known here
        else ++r.ignored;
    }
    if (!header) { r.fileRejected = true; ++r.rejected; r.errors.push_back(std::string(origin) + ": empty pack file"); }
    // P3: a feature whose required lines are missing is dropped whole (the gun keeps working without it).
    for (auto& g : r.guns) {
        g.pack = r.pack;
        auto drop = [&](const char* why) { ++r.rejected; r.errors.push_back(g.origin + ": " + g.name + ": " + why); };
        if (g.chamber) {
            const auto a = g.chamber->action;
            if ((a == Action::handle || a == Action::slide) && (!g.tacticalClip || !g.chargeClip)) { drop("CHAMBER handle / slide needs CLIP tactical and charge - action dropped"); g.chamber->action = Action::none; }
            if (a == Action::shotgun && !g.chargeClip) { drop("CHAMBER shotgun needs CLIP charge - action dropped"); g.chamber->action = Action::none; }
            if (a == Action::bolt && g.mode != ufg::FireMode::bolt) { drop("CHAMBER bolt needs mode bolt or lever - action dropped"); g.chamber->action = Action::none; }
        }
        if (g.magazine && (g.magazine->pieces.empty() || g.magazine->piece >= g.magazine->pieces.size())) { drop("MAGAZINE without its MAGPIECE lines - dropped"); g.magazine.reset(); }
        if (g.tubeFeed && g.mode != ufg::FireMode::bolt) { drop("FEED tube needs mode lever or bolt - dropped"); g.tubeFeed = false; }
        // FEED tube on a shotgun = a lever / bolt shotgun. The pack keeps the table with a
        // non-pump action, so no pump state applies; the gun's mode (lever / bolt) gives the cycle.
        if (g.tubeFeed) if (const auto* sg = g.shotgun ? &*g.shotgun : hazeShotgun::specification(g.base)) {
            if (sg->reload != hazeShotgun::ReloadType::ShellByShell) { drop("FEED tube on a magazine shotgun - dropped"); g.tubeFeed = false; }
            else { hazeShotgun::ShotgunSpec s = *sg; s.action = hazeShotgun::ActionType::SemiAutomatic; g.shotgun = s; g.leverShotgun = true; }
        }
        if (g.afterLoadPhase && !g.tubeFeed) { drop("PHASE afterload needs FEED tube - dropped"); g.afterLoadPhase = 0; g.afterLoadAlways = false; }
        // or a shell-loading shotgun (the pack SHOTGUN line, else the base / replaced core gun's table)
        const auto* clipShotgun = g.shotgun ? &*g.shotgun : hazeShotgun::specification(g.base);
        const bool shellShotgun = clipShotgun && clipShotgun->reload == hazeShotgun::ReloadType::ShellByShell;
        if (g.clipLoadPhase && !g.tubeFeed && !shellShotgun) { drop("PHASE clipload needs FEED tube or a shell-loading shotgun - dropped"); g.clipLoadPhase = g.clipLoadCount = 0; }
        if (g.clipLoadPhase && g.clipLoadPhase == g.afterLoadPhase) { drop("PHASE clipload equals the afterload value - dropped"); g.clipLoadPhase = g.clipLoadCount = 0; }
        // P5a-2: positions from the gun's group; each look = its kind's values, an exception replaces that field.
        if (g.ext) {
            const ExtGroup* grp = nullptr; for (const auto& x : groups) if (x.name == g.ext->group) grp = &x;
            if (g.ext) for (auto& l : g.ext->looks) if (l.magazine && (l.magazine->pieces.empty() || l.magazine->piece >= l.magazine->pieces.size())) {
                drop("MODANCHOR magazine without its magpiece lines - the look keeps the gun's magazine"); l.magazine.reset(); }
            if (!grp || grp->positions.empty()) { drop("MODSTYLE group has no MODSLOT in this file - extended modification dropped"); g.ext.reset(); }
            else {
                g.ext->positions = grp->positions;
                for (auto& pp : g.ext->positions) {   // the gun's own plugin item or a core slot kit only
                    const bool own = samePlugin(pp.kitPlugin, g.replace ? g.resource : g.plugin);
                    const bool core = samePlugin(pp.kitPlugin, "Haze_Arsenal.esp") && hazePartKits::of(pp.kitLocal) != nullptr;
                    pp.kitPending = !own && !core && !pp.kitPlugin.empty();   // a pack plugin of another file? settleKits decides
                }
                for (const auto& d : g.ext->defaults) {   // MODDEFAULT / MODCOST onto this gun's positions
                    ExtPosition* p = nullptr; for (auto& x : g.ext->positions) if (x.id == d.position) p = &x;
                    if (!p) { drop("MODDEFAULT / MODCOST names a position the group does not have - that line dropped"); continue; }
                    if (d.cost >= 0) p->free = d.cost == 1;
                    if (!d.hasDefault) continue;
                    int look = -1;
                    if (d.look != "-") for (std::size_t i = 0; i < g.ext->looks.size(); ++i) if (g.ext->looks[i].id == d.look && g.ext->looks[i].list == p->list) look = static_cast<int>(i);
                    if (d.look != "-" && look < 0) { drop("MODDEFAULT look is not in that position's list - that line dropped"); continue; }
                    p->hasDefault = true; p->defaultLook = look; p->defaultName = d.name;
                }
                for (const auto& c : g.ext->lookCosts) {   // per-look MODCOST onto the looks
                    const ExtPosition* p = nullptr; for (const auto& x : g.ext->positions) if (x.id == c.position) p = &x;
                    ExtLook* look = nullptr; if (p) for (auto& l : g.ext->looks) if (l.id == c.look && l.list == p->list) look = &l;
                    if (!look) { drop("MODCOST look names a position the group does not have or a look outside its list - that line dropped"); continue; }
                    look->free = c.free;
                }
                g.ext->lookCosts.clear();
                for (auto& l : g.ext->looks) {   // MODBLOCK: blocked position names -> indices
                    for (const auto& n : l.blockNames) {
                        int b = -1; for (std::size_t i = 0; i < g.ext->positions.size(); ++i) if (g.ext->positions[i].id == n) b = static_cast<int>(i);
                        if (b < 0 || g.ext->positions[static_cast<std::size_t>(b)].list == l.list) { drop("MODBLOCK names an unknown position or one of the look's own list - that line dropped"); continue; }
                        l.blocks.push_back(b);
                    }
                    l.blockNames.clear();
                }
                {   // G07-RAIL-01: MODALLOW / MODVARIANT onto positions and looks
                    auto& e = *g.ext; e.depends.assign(e.positions.size(), ExtDepend{});
                    auto pos = [&](const std::string& id) { for (std::size_t i = 0; i < e.positions.size(); ++i) if (e.positions[i].id == id) return static_cast<int>(i); return -1; };
                    auto lookIn = [&](int p, const std::string& id) -> int {   // -1 default ("-"), -2 unknown
                        if (id == "-") return -1;
                        for (std::size_t i = 0; i < e.looks.size(); ++i) if (e.looks[i].id == id && e.looks[i].list == e.positions[static_cast<std::size_t>(p)].list) return static_cast<int>(i);
                        return -2; };
                    auto findRule = [&](int c, int p) -> const ExtParentRule* {   // an existing rule only (nothing made)
                        const auto& d = e.depends[static_cast<std::size_t>(c)]; if (d.parent == p) return &d;
                        for (const auto& r : d.more) if (r.parent == p) return &r;
                        return nullptr; };
                    const ExtParentRule none{};
                    auto ruleOf = [&](int c, int p) -> ExtParentRule* {   // the rule of parent p for child c (made on first use; only for a line that passed)
                        if (c < 0 || p < 0 || c == p) return nullptr; auto& d = e.depends[static_cast<std::size_t>(c)];
                        if (d.parent < 0) d.parent = p; if (d.parent == p) return &d;
                        for (auto& r : d.more) if (r.parent == p) return &r;
                        d.more.push_back(ExtParentRule{}); d.more.back().parent = p; return &d.more.back(); };
                    for (const auto& x : e.allowLines) {
                        const int c = pos(x.child), p = pos(x.parent);
                        if (c < 0 || p < 0 || c == p) { drop("MODALLOW: unknown position or child = parent - that line dropped"); continue; }
                        const ExtParentRule* had = findRule(c, p); const auto& known = had ? *had : none;
                        ExtAllow a; a.parentLook = lookIn(p, x.parentLook); bool ok = a.parentLook != -2;
                        for (const auto& o : known.allow) ok &= o.parentLook != a.parentLook;
                        if (ok && x.looks == "*") a.all = true;
                        else if (ok && x.looks != "-") for (std::string_view h = x.looks; ok;) { const auto cut = h.find(','); const int l = lookIn(c, std::string(h.substr(0, cut)));
                            ok = l >= 0 && std::find(a.looks.begin(), a.looks.end(), l) == a.looks.end(); if (ok) a.looks.push_back(l);
                            if (cut == std::string_view::npos) break; h.remove_prefix(cut + 1); }
                        if (!ok) { drop("MODALLOW: parent look outside the parent list, a child look outside the child list, a repeated look or a second line for that parent look - that line dropped"); continue; }
                        ruleOf(c, p)->allow.push_back(std::move(a));
                    }
                    for (const auto& x : e.variantLines) {
                        const int c = pos(x.child), p = pos(x.parent);
                        if (c < 0 || p < 0 || c == p) { drop("MODVARIANT: unknown position or child = parent - that line dropped"); continue; }
                        const ExtParentRule* had = findRule(c, p); const auto& known = had ? *had : none;
                        ExtVariant v{lookIn(c, x.childLook), lookIn(p, x.parentLook), lookIn(c, x.display)};
                        bool ok = v.childLook != -2 && v.parentLook != -2 && v.display != -2;
                        for (const auto& o : known.variants) ok &= !(o.childLook == v.childLook && o.parentLook == v.parentLook);
                        if (!ok) { drop("MODVARIANT: a look outside its position's list or a second line for that child / parent state - that line dropped"); continue; }
                        ruleOf(c, p)->variants.push_back(v);
                    }
                    for (std::size_t c = 0; c < e.depends.size(); ++c) {   // no cycles: no parent path comes back to c (every parent)
                        std::vector<char> seen(e.depends.size(), 0); std::vector<int> todo; bool cycle = false;
                        eachParent(e.depends[c], [&](const ExtParentRule& r) { todo.push_back(r.parent); });
                        while (!todo.empty() && !cycle) {
                            const int p = todo.back(); todo.pop_back();
                            if (p < 0 || static_cast<std::size_t>(p) >= e.depends.size() || seen[static_cast<std::size_t>(p)]) continue;
                            if (static_cast<std::size_t>(p) == c) { cycle = true; break; }
                            seen[static_cast<std::size_t>(p)] = 1; eachParent(e.depends[static_cast<std::size_t>(p)], [&](const ExtParentRule& r) { todo.push_back(r.parent); });
                        }
                        if (cycle) { drop("MODALLOW / MODVARIANT: a parent cycle - the rules of that child position dropped"); e.depends[c] = ExtDepend{}; }
                    }
                    e.hasDepends = std::any_of(e.depends.begin(), e.depends.end(), [](const ExtDepend& d) { return d.parent >= 0; });
                    e.allowLines.clear(); e.variantLines.clear();
                }
                std::vector<std::array<int, 5>> seenPairs;   // resolved pair keys
                std::erase_if(g.ext->timePairs, [&](ExtTimePair& x) {   // MODTIMEPAIR positions / looks
                    auto side = [&](const std::string& pos, const std::string& look, int& p, int& l) {
                        p = -1; for (std::size_t i = 0; i < g.ext->positions.size(); ++i) if (g.ext->positions[i].id == pos) p = static_cast<int>(i);   // positionOf comes later
                        if (p < 0) return false;
                        if (look == "-") { l = -1; return true; }
                        const auto& pp = g.ext->positions[static_cast<std::size_t>(p)]; l = -2;
                        for (std::size_t i = 0; i < g.ext->looks.size(); ++i) if (g.ext->looks[i].list == pp.list && g.ext->looks[i].id == look) l = static_cast<int>(i);
                        if (l >= 0 && pp.hasDefault && pp.defaultLook == l) l = -1;   // the MODDEFAULT look = the default state
                        return l >= -1; };
                    const bool known = side(x.posA, x.lookA, x.a, x.la) && side(x.posB, x.lookB, x.b, x.lb);
                    if (!known) { drop("MODTIMEPAIR names a position / look the gun does not have - that line dropped"); return true; }
                    std::array<int, 5> key = x.a < x.b ? std::array<int, 5>{x.a, x.la, x.b, x.lb, static_cast<int>(x.clip)} : std::array<int, 5>{x.b, x.lb, x.a, x.la, static_cast<int>(x.clip)};
                    if (std::find(seenPairs.begin(), seenPairs.end(), key) != seenPairs.end()) { drop("MODTIMEPAIR the same pair and clip again (order / - = MODDEFAULT look) - the first line kept"); return true; }
                    seenPairs.push_back(key); return false; });
                std::erase_if(g.ext->follows, [&](const ExtFollow& x) {
                    const bool known = std::any_of(g.ext->positions.begin(), g.ext->positions.end(), [&](const auto& p) { return p.id == x.position; });
                    if (!known) drop("MODFOLLOW names a position the group does not have - that line dropped");
                    return !known; });
                for (auto& l : g.ext->looks) {
                    std::vector<hazeMods::Effect> own;
                    for (const auto& x : g.extExceptions) if (x.list == l.list && x.look == l.id) own.push_back(x.effect);
                    for (const auto& k : grp->kinds) if (k.list == l.list && k.kind == l.kind &&
                        std::none_of(own.begin(), own.end(), [&](const auto& e) { return e.field == k.effect.field; })) l.effects.push_back(k.effect);
                    l.effects.insert(l.effects.end(), own.begin(), own.end());
                }
                if (g.baseMods) { drop("MODSTYLE and MODS|base together - MODS dropped"); g.baseMods = false; }
            }
            g.extExceptions.clear();
        }
    }
    return r;
}
// of the REPLACE entries for core form plugin / local, the one to bind - its resource plugin is loaded
// (installed(resource)) and owns the weapon's winning record (lastFile). Several such entries (an old and a new text file of
// one pack): the newest file, else the first read; `ambiguous` reports it. -1 = none: the core gun keeps its own behaviour.
// A stale text file of a removed pack (its plugin gone / not the winner) never blocks the real pack.
template <class Installed> int pickReplace(const std::vector<Gun>& guns, std::string_view plugin, unsigned local, std::string_view lastFile,
                                           Installed installed, bool& ambiguous) {
    int pick = -1; ambiguous = false;
    for (std::size_t i = 0; i < guns.size(); ++i) {
        const auto& g = guns[i];
        if (!g.replace || !sameForm(g, plugin, local) || !installed(g.resource) || !samePlugin(lastFile, g.resource)) continue;
        if (pick < 0) { pick = static_cast<int>(i); continue; }
        ambiguous = true; if (g.fileTime > guns[static_cast<std::size_t>(pick)].fileTime) pick = static_cast<int>(i);
    }
    return pick;
}
inline Result parse(std::string_view text, std::string_view origin, const std::vector<Gun>& already = {}) {
    std::istringstream in{std::string(text)}; return parse(in, origin, already);
}
// after all files are read - a pending MODSLOT kit stays when its plugin is the plugin of a GUN
// line or the resource of a REPLACE line among the guns with the same PACK name; else it is dropped (no
// unrelated plugin's item is consumed). Returns the dropped count; each drop adds a line to errors.
inline unsigned settleKits(std::vector<Gun>& guns, std::vector<std::string>& errors) {
    unsigned dropped = 0;
    for (auto& g : guns) if (g.ext) for (auto& pp : g.ext->positions) if (pp.kitPending) {
        bool ok = false;
        for (const auto& o : guns) ok |= o.pack == g.pack && samePlugin(pp.kitPlugin, o.replace ? o.resource : o.plugin);
        pp.kitPending = false; if (ok) continue;
        ++dropped; errors.push_back(g.origin + ": " + g.name + ": MODSLOT kit is neither the gun's plugin item, a core slot kit nor an "
            "item of a plugin of the same pack - that position has no kit");
        pp.kitPlugin.clear(); pp.kitLocal = 0;
    }
    return dropped;
}

// the position index of a position id (none: -1); "-" / empty = no parent position.
inline int positionOf(const ModExt& e, std::string_view id) {
    if (id.empty() || id == "-") return -1;
    for (std::size_t p = 0; p < e.positions.size(); ++p) if (e.positions[p].id == id) return static_cast<int>(p);
    return -1;
}
// The shift a look follows: the shift of the look installed at its parent position, plus that look's own parent (<= 4 steps).
template <class Looks> std::array<float, 3> followShift(const ModExt& e, const Looks& looks, const ExtLook& look) {
    std::array<float, 3> s{}; const ExtLook* at = &look;
    for (int depth = 0; depth < 4; ++depth) {
        const int p = positionOf(e, at->parentPosition); if (p < 0 || static_cast<std::size_t>(p) >= looks.size()) break;
        const auto li = looks[static_cast<std::size_t>(p)]; if (li < 0 || static_cast<std::size_t>(li) >= e.looks.size()) break;
        at = &e.looks[static_cast<std::size_t>(li)];
        if (at->shift) for (int i = 0; i < 3; ++i) s[i] += (*at->shift)[i];
    }
    return s;
}
// (Z3-F01): the shift a MODFOLLOW base part follows - as a look naming that parent position.
template <class Looks> std::array<float, 3> positionShift(const ModExt& e, const Looks& looks, std::string_view position) {
    ExtLook at; at.parentPosition = std::string(position); return followShift(e, looks, at);
}
// The translation one pass adds to a followed part that already carries `applied`: only the difference (a repeated pass
// adds nothing, a removed look takes it all back); `applied` becomes `want`.
inline std::array<float, 3> followStep(std::array<float, 3>& applied, const std::array<float, 3>& want) {
    std::array<float, 3> d{}; for (int i = 0; i < 3; ++i) d[i] = want[i] - applied[i]; applied = want; return d;
}
// the looks counted in the gun's "[Mod N]" - every position with an installed
// look except a finish (kind "finish": paint / wood / metal, MODSWAP),.
inline constexpr std::string_view finishKind = "finish";
// the MODGUNNAME of the installed looks (first position in group order), else empty.
template <class Looks> std::string_view lookGunName(const ModExt& e, const Looks& looks) {
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e.looks.size() && !e.looks[static_cast<std::size_t>(li)].gunName.empty()) return e.looks[static_cast<std::size_t>(li)].gunName; }
    return {};
}
// the MODPARTCLIP replacement of clip `from` (lower case) in that view for the installed looks (first position in group
// order with one), else empty.
template <class Looks> std::string_view lookPartClip(const ModExt& e, const Looks& looks, bool first, std::string_view from) {
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li < 0 || static_cast<std::size_t>(li) >= e.looks.size()) continue;
        for (const auto& c : e.looks[static_cast<std::size_t>(li)].partClips) if (c.first == first && c.from == from) return c.to; }
    return {};
}
// the WEAP name with its gun name part replaced: "<prefix><name><tail>", prefix "Haze* " / "Haze " (else none),
// tail = the last " (T<digit>" ... to the end (else none). An empty name keeps the WEAP name.
inline std::string withGunName(std::string_view full, std::string_view name) {
    if (name.empty()) return std::string(full);
    std::size_t head = 0; for (std::string_view p : {std::string_view("Haze* "), std::string_view("Haze ")}) if (full.substr(0, p.size()) == p) { head = p.size(); break; }
    std::size_t tail = full.size();
    for (auto at = full.rfind(" (T"); at != std::string_view::npos && at >= head; at = at ? full.rfind(" (T", at - 1) : std::string_view::npos) {
        if (at + 3 < full.size() && full[at + 3] >= '0' && full[at + 3] <= '9') { tail = at; break; }
        if (!at) break;
    }
    return std::string(full.substr(0, head)) + std::string(name) + std::string(full.substr(tail));
}
template <class Looks> std::size_t lookCount(const ModExt& e, const Looks& looks) {
    std::size_t n = 0;
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e.looks.size() && e.looks[static_cast<std::size_t>(li)].kind != finishKind) ++n; }
    return n;
}
// R02: the reload phase of an insert-only clip (0 = play the full clip). magazineOut = this owner's magazine
// is out; tactical = the reload kind is "round chambered".
inline int insertPhase(const Gun& g, bool magazineOut, bool tactical) {
    if (!magazineOut) return 0;
    return tactical ? (g.insertTacticalClip ? 6 : 0) : (g.insertEmptyClip ? 5 : 0);
}
// the light node point of a flashlight look in the gun model
// frame - the lens plus the shift the look model follows (a look under a named parent node: the lens as written). With the
// tube the light sits <depth> behind the lens along the light axis (sign x direction; the tube's open end = the lens face);
// without one flashFront in front of it (off its own model's shadow).
inline constexpr float flashFront = .5f;
template <class Looks> std::array<float, 3> flashStart(const ModExt& e, const Looks& looks, const ExtLook& look, float sign, bool tube, float depth) {
    std::array<float, 3> p = look.flashlight ? look.flashlight->lens : std::array<float, 3>{};
    if (look.parentNode.empty() || look.parentNode == "-") { const auto s = followShift(e, looks, look); for (int i = 0; i < 3; ++i) p[i] += s[i]; }
    if (!look.flashlight) return p;
    const float k = tube ? -std::max(0.f, depth) : flashFront;
    for (int i = 0; i < 3; ++i) p[i] += sign * look.flashlight->direction[i] * k;
    return p;
}
// The muzzle point in the gun model frame for these installed looks: an installed look's MODANCHOR muzzle (last position wins,
// with its parent position's shift), else the gun's MUZZLE plus every installed look's shift. None without a point.
// (MuzzleAnchor.h - the shots; the flashlight starts at its lens, flashStart.)
template <class Looks> std::optional<std::array<float, 3>> muzzlePoint(const Gun& g, const Looks& looks) {
    std::optional<std::array<float, 3>> muzzle = g.muzzle;
    if (!g.ext) return muzzle;
    std::array<float, 3> shift = totalShift(*g.ext, looks);
    for (std::size_t p = 0; p < g.ext->positions.size() && p < looks.size(); ++p)
        if (const auto li = looks[p]; li >= 0 && static_cast<std::size_t>(li) < g.ext->looks.size() && g.ext->looks[static_cast<std::size_t>(li)].muzzle) {
            const auto& look = g.ext->looks[static_cast<std::size_t>(li)];
            muzzle = look.muzzle; shift = followShift(*g.ext, looks, look);
        }
    if (muzzle) for (int i = 0; i < 3; ++i) (*muzzle)[i] += shift[i];
    return muzzle;
}
// the laser-on effect gate - a laser anchor on a look of kind "laser". A laser anchor
// on another kind (integral-laser suppressor / sight) shows the beam but its effects always count.
inline bool laserGated(const ExtLook& l) { return l.laser && l.kind == "laser"; }
// The laser that shows (the first laser look in position order, as the beam): its dot colour; red without one.
inline constexpr std::array<float, 3> laserDotRed{1.f, .165f, .165f};
template <class Looks> std::array<float, 3> laserDotColour(const ModExt& e, const Looks& looks) {
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p)
        if (const auto li = looks[p]; li >= 0 && static_cast<std::size_t>(li) < e.looks.size() && e.looks[static_cast<std::size_t>(li)].laser)
            return e.looks[static_cast<std::size_t>(li)].laserColor.value_or(laserDotRed);
    return laserDotRed;
}
// MODBLOCK: the installed look that blocks position b (its index), else -1.
template <class Looks> int blockerOf(const ModExt& e, const Looks& looks, std::size_t b) {
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e.looks.size()) for (const int x : e.looks[static_cast<std::size_t>(li)].blocks) if (x == static_cast<int>(b)) return li; }
    return -1;
}
// (Uzi): the look position p counts as for open-fold - the installed look, else its MODDEFAULT look unless a
// MODBLOCK blocks the position; -1 = none.
template <class Looks> int foldLookAt(const ModExt& e, const Looks& looks, std::size_t p) {
    if (p >= e.positions.size() || p >= looks.size()) return -1;
    const int li = looks[p];
    if (li >= 0) return static_cast<std::size_t>(li) < e.looks.size() ? li : -1;
    const auto& pos = e.positions[p];
    return pos.hasDefault && pos.defaultLook >= 0 && static_cast<std::size_t>(pos.defaultLook) < e.looks.size() && blockerOf(e, looks, p) < 0 ? pos.defaultLook : -1;
}
// (FB): an effect that changes something (a 0 MODVALUE only clears the kind's value).
inline bool effectful(const hazeMods::Effect& x) { return x.op == hazeMods::Op::set || x.op == hazeMods::Op::flag || x.value != 0.f; }
// (FB addendum): what of a laser-kind look counts while it is off - its move_speed.
inline bool alwaysOn(const hazeMods::Effect& x) { return x.field == hazeMods::Field::moveSpeed; }
// some MODDEFAULT look of the gun has an effect - such a gun is not "unmodified = no modifiers" (a default laser look
// can never be switched on: its move_speed only).
inline bool defaultEffects(const ModExt& e) {
    for (const auto& p : e.positions)
        if (p.hasDefault && p.defaultLook >= 0 && static_cast<std::size_t>(p.defaultLook) < e.looks.size()) {
            const auto& l = e.looks[static_cast<std::size_t>(p.defaultLook)];
            if (std::any_of(l.effects.begin(), l.effects.end(), [&](const auto& x) { return effectful(x) && (!laserGated(l) || alwaysOn(x)); })) return true;
            if (std::any_of(l.tierEffects.begin(), l.tierEffects.end(), [&](const auto& x) { return effectful(x.effect) && (!laserGated(l) || alwaysOn(x.effect)); })) return true;
        }
    return false;
}
// the looks whose effects count - the installed looks (position order), then each position's MODDEFAULT look where
// nothing is installed and no MODBLOCK blocks it (foldLookAt). A laser-kind look: all its effects only while the laser is on
// and only the first installed one; else (off, a second laser, a default laser) its move_speed only (moveOnly).
// One flashlight look (an installed one first).
struct EffectLook { std::size_t position = 0; int look = -1; bool installed = false, moveOnly = false; };
template <class Looks> std::vector<EffectLook> effectLooks(const ModExt& e, const Looks& looks, bool laserOn) {
    std::vector<EffectLook> out; bool laserUsed = false, flashUsed = false;
    for (int pass = 0; pass < 2; ++pass)
        for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) {
            const int li = looks[p];
            if (pass == 0 ? li < 0 || static_cast<std::size_t>(li) >= e.looks.size() : li >= 0) continue;
            const int l = pass == 0 ? li : foldLookAt(e, looks, p);
            if (l < 0) continue;
            const auto& look = e.looks[static_cast<std::size_t>(l)];
            bool moveOnly = false;
            if (laserGated(look)) { if (pass == 1 || !laserOn || laserUsed) moveOnly = true; else laserUsed = true; }
            else if (look.flashlight) { if (flashUsed) continue; flashUsed = true; }
            out.push_back({p, l, pass == 0, moveOnly});
        }
    return out;
}
// B1: does any look of the gun carry MODTIERVALUE lines?
inline bool tierValues(const ModExt& e) { return std::any_of(e.looks.begin(), e.looks.end(), [](const auto& l) { return !l.tierEffects.empty(); }); }
// the effects that count of one effectLooks entry. `tier` = the instance's current absolute tier
// (hazeMods::currentTier; 0 = unknown) - a MODTIERVALUE of that tier replaces the look's own pct of its field.
inline std::vector<hazeMods::Effect> lookEffects(const ModExt& e, const EffectLook& x, std::uint8_t tier = 0) {
    const auto& l = e.looks[static_cast<std::size_t>(x.look)];
    std::vector<hazeMods::Effect> all = l.effects;
    if (tier) for (const auto& t : l.tierEffects) if (t.tier == tier) {
        std::erase_if(all, [&](const auto& f) { return f.field == t.effect.field && f.op == hazeMods::Op::pct; }); all.push_back(t.effect); }
    if (!x.moveOnly) return all;
    std::vector<hazeMods::Effect> out; for (const auto& f : all) if (alwaysOn(f)) out.push_back(f);
    return out;
}
// the state effects of the first open-fold look of each kind (installed, else MODDEFAULT) for the
// fold bits (1 bipod, 2 stock folded) - crouch_still ones only while braced, not_crouch_still ones only while not.
// Works without any installed look.
template <class Looks> std::vector<hazeMods::Effect> foldStateEffects(const ModExt& e, const Looks& looks, unsigned folded, bool braced) {
    std::vector<hazeMods::Effect> out; unsigned used = 0;
    for (std::size_t p = 0; p < e.positions.size(); ++p) {
        const int li = foldLookAt(e, looks, p); if (li < 0) continue;
        const auto& f = e.looks[static_cast<std::size_t>(li)].fold; if (!f || (f->kind != foldSight && (used & (1u << f->kind)))) continue; used |= 1u << f->kind;   // every sight look
        const bool isFolded = ((folded >> f->kind) & 1u) != 0;
        for (const auto& x : f->effects) if (x.folded == isFolded && (!x.crouchStill || braced) && (!x.notCrouchStill || !braced)) out.push_back(x.effect);
    }
    return out;
}
// the fold bits these looks start with (MODSTATEDEFAULT) - per kind the first fold look, as foldStateEffects. A stored
// bit means "flipped from that": shown = stored ^ defaultFolds.
template <class Looks> unsigned defaultFolds(const ModExt& e, const Looks& looks) {
    unsigned out = 0, used = 0;
    for (std::size_t p = 0; p < e.positions.size(); ++p) {
        const int li = foldLookAt(e, looks, p); if (li < 0) continue;
        const auto& f = e.looks[static_cast<std::size_t>(li)].fold; if (!f || (used & (1u << f->kind))) continue; used |= 1u << f->kind;
        if (f->startFolded.value_or(false)) out |= 1u << f->kind;
    }
    return out;
}
// the stored bits after a look change - a kind whose default changed starts in the new default.
template <class Looks> unsigned foldsAfter(const ModExt& e, const Looks& before, const Looks& after, unsigned stored) {
    return stored & ~(defaultFolds(e, before) ^ defaultFolds(e, after));
}
// the looks the sight choice sees - with the sights folded (bit 4) a sight-fold look counts as nothing
// at its position (no sightline / eyeref / eyedistance / altsight / OAR value; the next line aims).
template <class Looks> Looks sightLooks(const ModExt* e, Looks looks, unsigned folded) {
    if (!e || !((folded >> foldSight) & 1u)) return looks;
    for (std::size_t p = 0; p < looks.size(); ++p) { const auto li = looks[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e->looks.size() && e->looks[static_cast<std::size_t>(li)].fold && e->looks[static_cast<std::size_t>(li)].fold->kind == foldSight)
            looks[p] = static_cast<typename Looks::value_type>(-1); }
    return looks;
}
// G07-RAIL-01: may `look` (-1 = the default) stand on child position c with the parent states in `looks`?
// one parent rule's verdict for parent state pl (no line for pl = no limit).
inline bool ruleAllows(const ExtParentRule& r, int pl, int look) {
    for (const auto& a : r.allow) if (a.parentLook == pl) return a.all || std::find(a.looks.begin(), a.looks.end(), look) != a.looks.end();
    return true;
}
template <class Looks> bool allowedLook(const ModExt& e, const Looks& looks, std::size_t c, int look) {
    if (look < 0 || c >= e.depends.size()) return true;
    const auto& d = e.depends[c]; if (d.parent < 0) return true;
    bool any = false, ok = false;   // any parent allowing = allowed; only parents with a MODALLOW line take part
    eachParent(d, [&](const ExtParentRule& r) { if (r.allow.empty() || static_cast<std::size_t>(r.parent) >= looks.size()) return; any = true; ok = ok || ruleAllows(r, looks[static_cast<std::size_t>(r.parent)], look); });
    return !any || ok;
}
// the parent states (-1 = nothing / the default) under which `look` may stand on child position c, in
// list order. Empty = no parent state allows it. A position without a parent rule: {-1} (always allowed).
// of one parent rule (its position must exist).
inline std::vector<int> allowingStates(const ModExt& e, const ExtParentRule& r, int look) {
    std::vector<int> out; const auto& pp = e.positions[static_cast<std::size_t>(r.parent)];
    if (ruleAllows(r, -1, look)) out.push_back(-1);
    for (std::size_t l = 0; l < e.looks.size(); ++l)
        if (e.looks[l].list == pp.list && !(pp.hasDefault && pp.defaultLook == static_cast<int>(l)) && ruleAllows(r, static_cast<int>(l), look)) out.push_back(static_cast<int>(l));
    return out;
}
inline std::vector<int> allowingParents(const ModExt& e, std::size_t c, int look) {   // the FIRST parent position's states
    if (c >= e.depends.size() || e.depends[c].parent < 0 || static_cast<std::size_t>(e.depends[c].parent) >= e.positions.size()) return {-1};
    return allowingStates(e, e.depends[c], look);
}
// per parent position (definition order) the states that allow `look` on child c; any one of them is enough.
struct ParentNeed { int position = -1; std::vector<int> states; };
inline std::vector<ParentNeed> allowingAll(const ModExt& e, std::size_t c, int look) {
    std::vector<ParentNeed> out; if (c >= e.depends.size()) return out;
    eachParent(e.depends[c], [&](const ExtParentRule& r) { if (!r.allow.empty() && static_cast<std::size_t>(r.parent) < e.positions.size()) out.push_back({r.parent, allowingStates(e, r, look)}); });   // restricting parents only
    return out;
}
// a look used as a MODVARIANT display of child position c that no parent state allows
// there - shown through the variants only, never offered in the workbench list.
inline bool displayOnly(const ModExt& e, std::size_t c, int look) {
    if (look < 0 || c >= e.depends.size()) return false;
    bool shown = false; eachParent(e.depends[c], [&](const ExtParentRule& r) { for (const auto& v : r.variants) if (v.display == look) shown = true; });
    if (!shown) return false;
    for (const auto& n : allowingAll(e, c, look)) if (!n.states.empty()) return false;   // some parent allows it somewhere
    return !allowingAll(e, c, look).empty();
}
inline bool isParentOf(const ExtDepend& d, std::size_t parent) { bool is = false; eachParent(d, [&](const ExtParentRule& r) { is = is || r.parent == static_cast<int>(parent); }); return is; }
// The first child position whose installed look would not be allowed once position `parent` holds `next` (-1 = none).
template <class Looks> int blockingChild(const ModExt& e, Looks looks, std::size_t parent, int next) {
    if (parent >= looks.size()) return -1;
    looks[parent] = static_cast<typename Looks::value_type>(next);
    for (std::size_t c = 0; c < e.depends.size() && c < looks.size(); ++c)
        if (isParentOf(e.depends[c], parent) && looks[c] >= 0 && !allowedLook(e, looks, c, looks[c])) return static_cast<int>(c);
    return -1;
}
// What every position SHOWS (models, sight line, OAR values): the installed looks with the MODVARIANT displays applied.
template <class Looks> Looks visualLooks(const ModExt& e, const Looks& looks) {
    Looks v = looks; if (!e.hasDepends) return v;
    for (std::size_t c = 0; c < e.depends.size() && c < looks.size(); ++c) {
        bool done = false;   // the first parent (definition order) with a matching line decides
        eachParent(e.depends[c], [&](const ExtParentRule& r) {
            if (done || static_cast<std::size_t>(r.parent) >= looks.size()) return;
            for (const auto& x : r.variants)
                if (x.childLook == looks[c] && x.parentLook == looks[static_cast<std::size_t>(r.parent)]) { v[c] = static_cast<typename Looks::value_type>(x.display); done = true; break; } });
    }
    return v;
}
// the MODANCHOR hide names of the shown looks (positions -> look index, -1 = none), in position order.
template <class Looks> void lookHides(const ModExt& e, const Looks& looks, std::vector<std::string>& out) {
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e.looks.size()) for (const auto& n : e.looks[static_cast<std::size_t>(li)].hideNodes) out.push_back(n); }
}
// does the BELT rule apply to the installed looks (positions -> look index, -1 = none)? `what` = the
// matching entry ("*", "<list>/<id>") or "-" when off. A gun without extended looks: `*` and `<list>/-` entries apply.
template <class Looks> bool beltApplies(const Belt& b, const ModExt* e, const Looks* looks, std::string& what) {
    what = "-";
    if (b.any) { what = "*"; return true; }
    for (const auto& l : b.looks) {
        bool hit = false;
        if (!e || !looks) hit = l.id == "-";
        else for (std::size_t p = 0; p < e->positions.size() && p < looks->size() && !hit; ++p) {
            if (e->positions[p].list != l.list) continue;
            const auto li = (*looks)[p];
            hit = l.id == "-" ? li < 0 : li >= 0 && static_cast<std::size_t>(li) < e->looks.size() && e->looks[static_cast<std::size_t>(li)].id == l.id;
        }
        if (hit) { what = l.list + "/" + l.id; return true; }
    }
    return false;
}
// the first installed look's MODTIME of clip k (lookTimeNames index), else none.
// a MODTIMEPAIR line whose two positions match (installed look, -1 = default / MODDEFAULT) comes first.
template <class Looks> const std::array<double, 3>* lookTime(const ModExt& e, const Looks& looks, std::size_t k) {
    auto state = [&](int p) { if (p < 0 || static_cast<std::size_t>(p) >= looks.size() || static_cast<std::size_t>(p) >= e.positions.size()) return -2;
        int li = looks[static_cast<std::size_t>(p)]; if (li < 0 || static_cast<std::size_t>(li) >= e.looks.size()) return -1;
        const auto& pp = e.positions[static_cast<std::size_t>(p)]; return pp.hasDefault && pp.defaultLook == li ? -1 : li; };
    for (const auto& x : e.timePairs) if (x.clip == k && state(x.a) == x.la && state(x.b) == x.lb) return &x.t;
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e.looks.size() && k < lookTimeNames.size() && e.looks[static_cast<std::size_t>(li)].times[k])
            return &*e.looks[static_cast<std::size_t>(li)].times[k]; }
    return nullptr;
}
inline double insertLength(const Gun& g, bool tactical, bool firstPerson, bool sneak) {
    const auto& c = tactical ? g.insertTacticalClip : g.insertEmptyClip;
    return c ? (*c)[firstPerson ? 0 : 1][sneak ? 1 : 0] : 0;
}
// R03: the seat pose N of the gun's hand magazine with the offsets of the installed looks (none: no MAGHAND N).
template <class Looks> std::optional<HandSeat> handSeat(const Gun& g, const Looks& looks, unsigned id) {
    const HandSeat* base = nullptr; for (const auto& s : g.handSeats) if (s.id == id) base = &s;
    if (!base) return std::nullopt;
    HandSeat r = *base;
    if (g.ext) for (std::size_t p = 0; p < g.ext->positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li < 0 || static_cast<std::size_t>(li) >= g.ext->looks.size()) continue;
        for (const auto& o : g.ext->looks[static_cast<std::size_t>(li)].seatOffsets) if (o.id == id) for (int i = 0; i < 3; ++i) r.t[i] += o.d[i]; }
    return r;
}
// R01: the unit sight line (rear -> front, gun model frame) the first-person aim lock uses:
//  1. an installed look with a sightline (a MODGLOBAL position's look first, else position order)
//  2. else, an installed look of kind sight / scope without one: none (the barrel +Y, as before)
//  3. else the gun's SIGHTLINE (no sight installed; grips, paint, lasers ... do not block it)
//  4. else none (+Y)
inline std::optional<std::array<float, 3>> unitLine(const std::array<float, 6>& s) {
    std::array<float, 3> d{s[3] - s[0], s[4] - s[1], s[5] - s[2]};
    const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (!(n > 0)) return std::nullopt;
    for (auto& c : d) c /= n;
    return d;
}
template <class Looks> std::optional<std::array<float, 3>> sightAxis(const Gun& g, const Looks& looks) {
    const ExtLook* best = nullptr; bool bestGlobal = false, sightInstalled = false;
    if (g.ext) for (std::size_t p = 0; p < g.ext->positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li < 0 || static_cast<std::size_t>(li) >= g.ext->looks.size()) continue;
        const auto& l = g.ext->looks[static_cast<std::size_t>(li)];
        if (blockerOf(*g.ext, looks, p) >= 0) continue;   // a blocked position (kit over the sight) gives none
        sightInstalled |= l.kind == "sight" || l.kind == "scope";
        if (!l.sightline) continue;
        bool global = false; for (const auto& gl : g.ext->globals) global |= gl.position == g.ext->positions[p].id;
        if (!best || (global && !bestGlobal)) { best = &l; bestGlobal = global; } }
    if (best) return unitLine(*best->sightline);
    if (!sightInstalled && g.sightline) return unitLine(*g.sightline);
    return std::nullopt;
}
// (sight calibration): the same choice as sightAxis with its identity - the raw line (none: the barrel) and the look
// "<list>/<id>" it belongs to ("" = the gun's own SIGHTLINE or the barrel with no sight; a sight look without a line keeps its id).
// eyeRef 0 = the line's rear point (the gun's own SIGHTLINE: the rear sight), 1 = its front point (a sight look: the
// lens; an optic line's rear point is synthetic); eyeDistance > 0 = the look's own eye relief distance.
// the first shown look with a second sight (MODANCHOR altsight), position order; nullptr = none.
template <class Looks> const ExtLook* altLook(const ModExt& e, const Looks& looks) {
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e.looks.size() && e.looks[static_cast<std::size_t>(li)].alt) return &e.looks[static_cast<std::size_t>(li)]; }
    return nullptr;
}
struct SightChoice { std::optional<std::array<float, 6>> line; std::string look; int eyeRef = 0; float eyeDistance = 0.f; };
template <class Looks> SightChoice sightChoice(const Gun& g, const Looks& looks, bool alt = false) {
    if (alt && g.ext) if (const auto* l = altLook(*g.ext, looks))   // the applied second sight (own calibration key)
        return {l->alt->line, l->list + "/" + l->id + "#alt", 1, l->alt->eyeDistance};
    const ExtLook* best = nullptr; const ExtLook* sight = nullptr; bool bestGlobal = false;
    if (g.ext) for (std::size_t p = 0; p < g.ext->positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li < 0 || static_cast<std::size_t>(li) >= g.ext->looks.size()) continue;
        const auto& l = g.ext->looks[static_cast<std::size_t>(li)];
        if (blockerOf(*g.ext, looks, p) >= 0) continue;   // the Roni kit blocks the G18C sight under it
        if ((l.kind == "sight" || l.kind == "scope") && !sight) sight = &l;
        if (!l.sightline) continue;
        bool global = false; for (const auto& gl : g.ext->globals) global |= gl.position == g.ext->positions[p].id;
        if (!best || (global && !bestGlobal)) { best = &l; bestGlobal = global; } }
    if (best) return {best->sightline, best->list + "/" + best->id, best->eyeRef < 0 ? 1 : best->eyeRef, best->eyeDistance};
    if (sight) return {std::nullopt, sight->list + "/" + sight->id, sight->eyeRef < 0 ? 1 : sight->eyeRef, sight->eyeDistance};
    return {g.sightline, "", 0, g.sightEye};   // SIGHTEYE
}
//
// the sights are folded (bit 4) with a sight-fold look shown, and what aims is not an installed look - the default look of
// its position (MODDEFAULT / alias) or no look (the gun's own line / the barrel). installed: the installed looks (-1 = the
// default), shown: what the positions show. An installed optic (ACR backup sight folded under it) keeps the bonus.
template <class Looks> bool basicSightFolded(const Gun& g, const Looks& installed, const Looks& shown, unsigned folded);
// is `look` the default alias of position p (choosing it = back to the default)?
inline bool defaultAlias(const ModExt& e, std::size_t p, std::size_t look) {
    return p < e.positions.size() && e.positions[p].hasDefault && e.positions[p].defaultLook == static_cast<int>(look);
}
inline bool freePosition(const ModExt& e, std::size_t p) { return p < e.positions.size() && e.positions[p].free; }
template <class Looks> bool basicSightFolded(const Gun& g, const Looks& installed, const Looks& shown, unsigned folded) {
    if (!g.ext || !((folded >> foldSight) & 1u)) return false;
    const auto& e = *g.ext; bool fold = false;
    for (std::size_t p = 0; p < e.positions.size() && p < shown.size(); ++p) { const auto li = shown[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e.looks.size() && e.looks[static_cast<std::size_t>(li)].fold &&
            e.looks[static_cast<std::size_t>(li)].fold->kind == foldSight) fold = true; }
    if (!fold) return false;
    const auto aimed = sightLooks(&e, shown, folded); const auto c = sightChoice(g, aimed);
    if (c.look.empty()) return true;
    for (std::size_t p = 0; p < e.positions.size() && p < aimed.size(); ++p) { const auto li = aimed[p];
        if (li < 0 || static_cast<std::size_t>(li) >= e.looks.size()) continue;
        const auto& l = e.looks[static_cast<std::size_t>(li)]; if (l.list + "/" + l.id != c.look) continue;
        const int in = p < installed.size() ? static_cast<int>(installed[p]) : -1;
        return in < 0 || defaultAlias(e, p, static_cast<std::size_t>(in)); }
    return true;
}
// The kit change of one position: -1 used, +1 returned, 0 nothing. installed: the look there now (-1 = default / none),
// next: the look wanted (-1 = back to the default). Paid: default -> look -1, look -> default +1, look -> look 0 (one used,
// the old one returned); free positions and default -> default: 0.
// a paid look = an installed look on a paid position that is not a free look (MODCOST ...|look|free).
inline bool paidLook(const ModExt& e, std::size_t p, int look) {
    return look >= 0 && static_cast<std::size_t>(look) < e.looks.size() && !freePosition(e, p) && !e.looks[static_cast<std::size_t>(look)].free;
}
inline int kitDelta(const ModExt& e, std::size_t p, int installed, int next) {
    if (installed == next) return 0;
    return (paidLook(e, p, installed) ? 1 : 0) - (paidLook(e, p, next) ? 1 : 0);
}
// The bare muzzle's shift: every installed look's shift.
template <class Looks> std::array<float, 3> totalShift(const ModExt& e, const Looks& looks) {
    std::array<float, 3> s{};
    for (std::size_t p = 0; p < e.positions.size() && p < looks.size(); ++p) { const auto li = looks[p];
        if (li >= 0 && static_cast<std::size_t>(li) < e.looks.size() && e.looks[static_cast<std::size_t>(li)].shift)
            for (int i = 0; i < 3; ++i) s[i] += (*e.looks[static_cast<std::size_t>(li)].shift)[i]; }
    return s;
}
// The gun row the systems read for a pack gun: the base row with the pack's own values.
inline Variant row(const Variant& base, const Gun& g, const char* name, const char* owner) {
    Variant v = base;
    v.name = name; v.owner = owner; v.capacity = g.capacity; v.mode = g.mode; v.cal = g.ammo; v.rate = g.rate; v.semiInterval = g.semiInterval;
    if (g.timing[0]) { v.firstLength = g.timing[0]->length; v.firstSound = g.timing[0]->sound; }
    if (g.timing[1]) { v.thirdLength = g.timing[1]->length; v.thirdSound = g.timing[1]->sound; }
    return v;
}
// P3: the 0.99.9 chamber rules of a pack gun (no CHAMBER: none of them - a pack gun never inherits the base's, its
// clips are its own).
inline hazeChamber::Traits chamberTraits(const Gun& g) {
    hazeChamber::Traits t;
    if (!g.chamber) return t;
    const auto a = g.chamber->action;
    t.rounds = g.chamber->closed ? 1 : 0;
    t.clipSplit = a == Action::handle || a == Action::slide; t.slide = a == Action::slide;
    t.openSplit = t.clipSplit && !g.chamber->closed;
    t.bolt = a == Action::bolt; t.boltInsertClip = t.bolt && g.tacticalClip.has_value(); t.chargeShotgun = a == Action::shotgun;
    for (int fp = 0; fp < 2; ++fp) for (int s = 0; s < 2; ++s) {
        // CLIP order: 1P stand, 1P sneak, 3P stand, 3P sneak -> [first person][sneak]
        if (g.tacticalClip) { const double v = (*g.tacticalClip)[fp ? 0 : 1][s]; t.tactical[fp][s] = {v, v}; }
        if (g.chargeClip) { const double v = (*g.chargeClip)[fp ? 0 : 1][s]; t.charge[fp][s] = {v, v}; }
    }
    return t;
}
// Its timing traits: the base traits with the pack's postures.
inline hazeGun::Traits traits(const hazeGun::Traits& base, const Gun& g) {
    auto t = base;
    hazeGun::Timing* slots[6]{&t.reloadFirst, &t.reloadThird, &t.reloadThirdSneak, &t.cycleFirst, &t.cycleThird, &t.cycleThirdSneak};
    for (std::size_t i = 0; i < 6; ++i) if (g.timing[i]) *slots[i] = *g.timing[i];
    return t;
}
}
