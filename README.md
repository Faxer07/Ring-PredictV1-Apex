# Ring-PredictV1-Apex(Open Scorce)
This is my first iteration of Ring Predict; this is an extremely basic build, but the basics of what it does are to grab publicly known ring data and detect the top 3 most likely ring locations; this build was made in a couple of hours, and I am planning on making a more complex build. I go into more detail on how it works in the README.
Apex Legends ring placement


Upload a photo or drag the zone to the correct spot; you can see the zone with 95% accuracy

not a cheat, it just makes already existing information easier to obtain. You will not be banned for this 


Apex Legends works its rings backward. It picks the point at which the match will end and then draws each larger ring around the smaller one so the first ring you see is in fact the last one it's chosen. Right near the edge of the playable area each of the larger rings is also being pushed back towards a fixed point on the map which I refer to as O.

Respawn haven't published this rule. I worked it out from 942 pro matches played between April and November 2026 and then verified it on games it hadn't seen.

Test Obeys the direction limit Obeys the distance limit Random direction would pass
All 942 matches (3,765 ring steps) 100% 99.5% 56%
218 matches held back from the fit (872 steps) 99.8% 99.7% 59%
5,591 games from a separate archive (rings 1 to 2 only) 99.9% to 100%, by map not tested 27% to 31%

Knowing the rule doesn't in any way make the final zone easy to call as the end zone itself is random. With ring 2 showing my best single guess at ring 5 on average covers about 19% of the real one.

Contents
Using this in a match
Where games end
Ring sizes, timing and damage
The math
How well it fits
Predicting the next ring
How rings behave
Community claims, checked
Data
Caveats
Sources
Using this in a match

Learn where O is on each map and read every ring against it. Ring 2 is your ruler so you don't have to judge in meters.

Map where O is: Ring 2 is "far out" beyond Same, in ring 2 widths
E-District West side of Energy Bank 560 m 0.85
Storm Point Just west of Lift 585 m 0.77
Olympus Hammond Labs 560 m 0.85
World's Edge Just north of Harvester 690 m 1.04
Ring 1 appears. Expect ring 2 to make contact with its edge (it does so in 72-89% of games depending on the map). If ring 1 is more than 200m from O then look first at the edge which is farthest from O. Ring 2 will pull within 45° of that direction 61% of the time and will pull back towards O only 13% of the time.
Ring 2 appears. Check how far its center is from O.
Beyond the distance in the table, ring 3 hits the far edge 66% to 95% of the time depending on the map.
Within 380m (i.e. roughly half the width of ring 2) ring 3 is heading back towards O in 47% to 62% of games and very rarely reaches the edge.
In between, it's mixed.
Narrow it down. The center of the final zone is always within 279 m of the center of ring 2 (330 m on Storm Point), 152 m of the center of ring 3 and 51 m of the center of ring 4.
Don't count on the pull carrying on. From one ring to the next it reverses 23%-36% of the time.
Plan one ring. From ring 2 the center of my best guess for ring 3 is inside the real ring 99% of the time. For the final zone that's down to 22%.
Where games end

Some named locations have vastly more endings than others. A game counts for the location that is at the center of its ring 5.

Map Games Most common Rarely or never
E-District 2,520 Energy Bank 17% City Hall 12% Draft Point 10% Electro Dam 7% Humbert Labs 7% Galleria (0 games) Resort (3) Shipyard Arcade (7)
Storm Point 2153, Barometer 9%, Lift 9%, North Pad 6%, The Wall 6%, Ceto Station 5%. Command Center (2), Zeus Station (9)
Olympus 865 Rift 8%, Somers University 8%, Grow Towers 7%, Gardens 6%, Bonsai Plaza 5% Icarus (1), Turbine (3), Gravity Engine (4)
World's Edge 1,001 - Sorting Factory 8%, Thermal Station 8%, Harvester 6%, Skyhook East 6%, Skyhook West 6% Tree Settlement (2), old Big Maude (4), Launch Site (5), The Geyser (6)

The same ground keeps coming up. I've marked the busiest fifth of each map's end area using only the archive, and about 70% of pro match endings fall within that area.

Storm Point and World's Edge are both fairly close to the middle. If you draw a circle around O out to the furthest end then the inner half of that circle contains 78% of the endings on Storm Point and 73% on World's Edge. E-District (54%) and Olympus (50%) are both very close to the 50% you'd expect with an even spread.

World's Edge names are as per the Season 30 rework. Sorting Factory has replaced Lava Siphon, and Tree Settlement has replaced The Tree. Big Maude has moved into Landslide, so the count is for the old spot.

Ring sizes, timing and damage

Sizes are fixed for each map (they don't vary at all across the 942 matches). Damage lands every 1.5 seconds and is community wiki damage.

Ring World's Edge, E-District Storm Point Olympus Damage per tick
1 1,346 m 1,575 m 1,118 m 3
2 660 m 762 m 660 m 4
3 406 m 406 m 406 m 10
4 203 m 203 m 203 m 15
5 102 m 102 m 102 m 20
6 closes to a point closes to a point closes to a point 25

Median start time from the beginning of the match, then how long the ring takes to close:

Ring World's Edge, E-District Storm Point Olympus Edge speed (units/s)
1 2:05, 259 s 2:05, 276 s 2:05, 256 s 160 (Storm Point 170)
2 8:34, 96 s 8:51, 114 s 8:31, 64 s 140
3 11:49, 42 s 12:24, 58 s 11:14, 42 s 120
4 14:10, 47 s 15:02, 47 s 13:35, 47 s 85
5 16:21, 50 s 17:13, 50 s 15:46, 50 s 40
6 18:20, 120 s 19:12, 120 s 17:45, 120 s fixed time

The waits between rings are 129, 99, 99, 84 and 69 seconds on all four maps. For rings 1 to 5, closing time is:

$$T_{close} = \frac{r_{old} - r_{new}}{v}$$

Here, v is the edge speed. Ring 1 starts as a circle with radius 68,000 units on E-District and World's Edge, 78,000 on Storm Point, and 63,000 on Olympus. When a new ring touches the old edge, one side is stationary, and the other is moving at 2v (so ring 2 is moving at about 7.1 m/s).

Changes over time
Aug 2020: a patch stopped late rings from centering on unplayable ground and made the pull harder to read. Two more in early 2021 cut back and then removed the Kings Canyon endings from Mirage Voyage (wiki history).
Season 18, August 2023: ring 1 grew approximately 10% wider and pretty much all the timings and speeds were different (EA).
Season 31, November 3rd 2026: the patch notes make no mention of any ring changes and the 155 matches I've got from after that date still adhere to the rule.

Controller legends can also show you the next ring early at a Ring Console, once per ring at each console (Dot Esports).

The math

The game starts at the end and builds ring 4 around ring 5, ring 3 around ring 4 and so on out to ring 1. At each stage it has an inner ring (center ci, radius ri) and requires a center co for the outer ring (radius ro). All lengths are in game units (1 unit = 1 inch) so 1,000 units = 25.4 m.

1. Find the reach. E is how far from O the outer ring would extend if it were sitting centered on the inner one.

$$E = \lVert c_i - O \rVert + r_o$$

2. Turn it into a push. f runs from 0 (free) to 1 (fully forced).

$$f = \min\left(1,\ \max\left(0,\ \frac{E - E_0}{W}\right)\right)$$

3. Choose a direction. $\theta_O$ is the angle pointing from the inner center to O and U(a, b) is a uniformly distributed random number between a and b.

$$H = 180^\circ - 150^\circ f, \qquad \theta = \theta_O + U(-H,\ H)$$

4. Choose a distance. The square root will spread the picks out evenly over the area.

$$d = (r_o - r_i)\sqrt{U(f,\ 1)}$$

5. Fit the outer ring.

$$c_o = c_i + d\,(\cos\theta,\ \sin\theta)$$
f Direction to the outer center Share of the largest possible distance What you see
0 any 0% to 100% The inner ring can sit anywhere inside the outer one
0.5 within 105° of O 71% to 100% The inner ring leans away from O
1 within 30° of O 100% The inner ring touches the outer edge, on the side away from O
Constants
Map: Radii of rings 1 to 5: E0 W O on the square map (across, down). Farthest ending from O.
E-District 26,500 / 13,000 / 8,000 / 4,000 / 2,000 30,000 10,000 45.7%, 53.6% 907 m
Storm Point 31,000 / 15,000 / 8,000 / 4,000 / 2,000 35,000 10,000 50.9%, 46.1% 1,409 m
Olympus 22,000 / 13,000 / 8,000 / 4,000 / 2,000 30,000 10,000 51.5%, 53.8% 930 m
World's Edge 26,500 / 13,000 / 8,000 / 4,000 / 2,000 30,000 15,000 50.6%, 54.6% 1,115 m

The radii are all taken directly from the data. E₀, W, O and the 150° are all my own fits. Left to their own devices E₀ and W come within 1% of those round numbers on every map and the final wedge comes within 0.2° of 30°.

Ring 6 closes on the center of ring 5 in around 98% of the games. In the other 2% it's off by as much as 10 m.

Two consequences

Every ring is fully contained within the one before it, which is what limits how far the end can be from any of the rings you can actually see. That's where the 279, 152 and 51m limits come from.

$$\lVert c_5 - c_k \rVert \le r_k - r_5$$

Ring 2 will normally just touch Ring 1 as Ring 1 is so large. Once Ring 2's center is 343 m from O on E-District, 356 m on Storm Point, 457 m on Olympus or 470 m on World's Edge then placement is fully forced and a large amount of each map is further out than that.

Worked example

Game 7 of the 2026 Split 2 Playoffs final in Las Vegas on Olympus. The last ring closed in Rift 613m from O.

Step Inner ring's distance from O E f Direction: allowed, actual Distance: minimum, actual
Ring 4 around ring 5 613 m 28,128 0 any, 129° 0%, 65%
Ring 3 around ring 4 634 m 32,958 0.30 136°, 103° 54%, 56%
Ring 2 around ring 3 649 m 38,548 0.85 52°, 43° 92%, 100%
Ring 1 around ring 2 564 m 44,198 1 30°, 21° 100%, 100%

Players saw it in the opposite order. Ring 2 came up right in the center at 564 m from O, just past the 560 m mark, and ring 3 came up tight against its edge on the outward side.

What the old scripts show

The ring script in R5Reloaded (a community mod) works in the same way. There's a comment in there which states that pushing the rings in towards the center leaves more playable space and "makes the end zone a bit harder to work out" at the start.

The script just spreads the end evenly across the disk around the middle of the map's loot and then moves it to a nearby drop node if one is available (Ring Console's analysis). The live game appears to do the same. 11 pairs of games, all played at least a week apart, ended within a meter of each other and that would be less than one in a million by chance.

How well it fits

The direction limit holds for all 3,745 moves in the 942 matches with no tolerance (In the other 20 steps the ring didn't move at all). Building inward from ring 1 is a vastly worse fit on every map, even with its constants left free.

Any rule looks perfect on the data it's been trained on so I also ran it blind. With every constant fixed on the 724 matches prior to October, 865 of the 867 subsequent moves remained within the direction limit and the other two were just about a third of a degree outside. Distance held in 869 of the 872 steps.

The rule falls short in two places, both on rings 3 and 4:

All 18 steps that break the distance limit put the ring in either ring 3 or 4 and in 13 of those cases the ring barely moved at all. That's exactly what the mod's script does. For the smaller rings it checks that the new center is on usable ground, it loosens the distance limits after 36 and 72 attempts respectively and leaves the ring in place after 108.
These rings aren't spread out over their limits at all. If two games finish within 10 m of each other their ring 4 centers are typically 15 m apart (a pick would give 42 m). I suppose the game is just turning down a lot of the ground around an ending but I can't see what it's after.
Predicting the next ring

Start with where the previous games have ended ($P(c_5)$) and weight each spot by how likely it is to produce the rings that you can see. After ring 2:

P(c5|c1,c2) is proportional to P(c5) times the double integral of p(c4|c5) x p(c3|c4) x p(c2|c3) x p(c1|c2) with respect to c3 and c4.

The final factor doesn't involve c5 so once ring 2 is up ring 1 has nothing further to tell you. Each step is an even spread over the allowable slice with H in radians:

$$p(c_o \mid c_i) = \frac{1}{H\,(r_o - r_i)^2\,(1 - f)}$$

At f = 1 the slice reduces down to a 60 degree arc with the picks equally spaced along it.

I scored this on the 218 held back matches. The score is the share of the real ring that the guessed circle covers. "Ceiling" is the best possible score you could get if the game had been played exactly according to the rules.

Seen Guess This rule Ceiling Ring shrinks in place Follow the latest pull
Rings 1 and 2 ring 3 77% 75% 62% 67%
Rings 1 and 2 ring 4 44% 46% 23% 25%
Rings 1 and 2 ring 5 19% 24% 6% 6%
Rings 1 to 3 ring 4 58% 66% 50% 50%
Rings 1 to 4 ring 5 60% 65% 51% 55%

(The ceilings are just estimates so that a genuine score can fall above one.) The odds are genuine too: the actual final zone fell within the' 50%' zone 52% of the time and within the' 80%' zone 81% of the time. A model that has learned the behavior of rings 3 and 4 should do better.

How rings behave

All the figures are from the 942 matches.

How often each ring touches the one before it. A touch is defined as getting at least 98% of the way to the edge.

Map Ring 2 Ring 3 Ring 4 Ring 5
E-District 85% 32% 13% 8%
Storm Point 89% 60% 34% 23%
Olympus 87% 47% 23% 12%
World's Edge 72% 26% 16% 11%

Where the next ring goes: "Out" is within 45° of straight away from O, "back" is more than 90° from that and the rest go sideways. All maps are combined.

Current ring's center: Ring 2 to 3: out / back; Ring 3 to 4: out / back; Ring 4 to 5: out / back
under 380 m from O 20% / 55% 20% / 49% 25% / 48%
380 to 560 m 46% / 32% 19% / 66% 20% / 56%
560 to 710 m 78% / 7% 42% / 34% 23% / 51%
over 710 m 100% / 0% 54% / 16% 44% / 25%

How often does the pull change direction as compared to the previous pull?

Pull into Same way (within 45°) Reverses (more than 90°)
ring 3 56% 23%
ring 4 35% 36%
ring 5 40% 31%
Community claims, checked

We don't have an official description of the algorithm. All we've got is it from the patch notes, the analysts and people who've read the old game scripts.

Claim Source What my tests show
The ending is picked first and the rings are then built outwards. Info dump (calls it unproven), ccamfps guide (states it as fact): Supported.
Old scripts narrow the angle down to the middle of the 30k-40k range (Ring Console: almost spot on). E-District and Olympus still use those figures. The live wedge is much tighter (30 degrees either side rather than 60) and also takes the ring radius into account.
Predict by adding or subtracting two vectors: map middle to ring 1 and ring 1 to ring 2. CCAMPS guide: Not tested as written. The ring 1 to ring 2 pulls alone following the rule score lower than the full rule.
A ring that touches the edge will keep pulling that way and a gap will send it back. CCAMPS guide: Partly true. After a touch 49% to 61% go the same way and 10% to 19% reverse. After a gap 37% to 53% reverse.
One counter pull is likely to be followed up by another Ccamfps guide. Only a little: 49% v 32% into ring 4 and 37% v 28% into ring 5.
Zones can be predicted with over 90% accuracy according to the ccamfps guide. Not from ring 2. My best guess ends up within the guide's own 75m margin 38% of the time and a perfect version of this rule would be expected to get about 44%.
Endings will avoid out of bounds, lava, most of the water, the PvE areas and a few of the objects. Info dump: haven't actually tested it directly but that would explain the gaps between the endings.
A ring must be more than half playable. ccamfps guide Unconfirmed. Ring Console couldn't pin down 50%
Published no-end areas are hard bans. Apex Legends Status is true on Olympus (0 of 133 pro matches). 20% of matches ended in one on Storm Point and 25% on World's Edge. Ring Console also found a number of exceptions.
Respawn change the generator without patch notes. Info dump: my data starts later in September 2025. Nothing changed between April and November 2026.

Art director Kevin Graves in 2026 said the team wanted players to "feel good about where the rings are going to go down" (AltChar). There was an article at the time speculating around a ring rework in Season 31, which of course didn't come.

Data
Source What it holds Used for
Apex Ring Lab by Eastiro 942: matches with every ring and replay timing (870 from the ALGS and 72 from the Esports Nations Cup qualifiers). Fitting the rule, sizes and timing.
placement.gg ring archive, packaged in apex-algs-model: 6,042 games on current ring settings (ring 1, ring 2 and the final spot). Independent check and past endings for predictions.

For the independent check I've only used the archive games not tagged as ALGS and dropped 21 that appear in both sources. The archive rounds ring centers to a grid of 35 to 41 m so I've allowed one grid step error.

Map Games Obey the rule Random direction would pass
E-District 2,213 99.95% 29%
Storm Point 1,831 99.95% 27%
Olympus 728 99.9% 31%
World's Edge 819 100% 28%
Caveats
This is my own inference from the match data. Respawn have not confirmed any of it.
A patch could change the generator at short notice and the fit only applies from April to November 2026.
The archive check only covers the step from ring 1 to ring 2.
I didn't model the banned ground or the habits of rings 3 and 4 so a predicted spot could end up anywhere the game would never actually end.
Only 8 of the fixtures in the prediction test were on Olympus.
I have no games from Broken Moon or Kings Canyon, so neither map is covered.
Sources
apex-ring-lab and apex-algs-model
Ring Console: old script geometry, playable ground, banned-zone audit
R5Reloaded ring script
Zone prediction info dump
ccamfps guide to endzone prediction
The Ring, community wiki
EA patch notes: Resurrection, Season 31
Apex Legends Status map
ApexDB on World's Edge
AltChar and Dot Esports

