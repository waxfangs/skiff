SKIFF

A pocket effects rack for the TrimUI Brick. Your synth goes in through a
USB-C audio adapter, through a chain of up to six effects made for ambient,
drone and meditative music, and out to headphones or a speaker.

CONNECTING
Plug the USB-C audio adapter into the Brick. Synth out -> the adapter's
input (pink). Headphones or speaker -> the adapter's output. Launch SKIFF.
The adapter can also be plugged in after launch. Start with the synth's
volume low-ish and use L2 / R2 (input trim) so the IN meter stays out of
the amber.

THE CHAIN
Six slots in a row, left to right, like pedals. Sound flows from IN through
slot 1, 2 ... 6 to OUT, so the order matters: a reverb after a delay sounds
different from a delay after a reverb. Effects you switch off ring out
naturally instead of cutting dead.

THE RACK
The screen is a small modular synth case. Your sound comes in through the
IN module on the left, runs down patch cables through the six effect
modules and leaves through the OUT module on the right. IN and OUT each
have a column of meter lights.

Every module comes from one of eight made-up makers, each with its own
house style (inspired by real modular makers, not copies of them):
  SILVERLINE  calm brushed aluminium     the spacious, gentle effects
  WESTWIND    cream, dark sections and   the strange and playful ones
              a different coloured knob
  IRONWORKS   black, pinstripes, a red   the heavy ones
              corner mark
  CLEARFIELD  black, crisp type and a    the practical tools
              coloured title band
  LANTERN     black with line drawings   the magical ones (FREEZE,
              and a ring that lights up  INFINITE, SHIMMER ...)
  MAGNETIC    brushed steel like a tape  the vintage ones, with a VU
              deck                       meter that moves with the sound
  STANDARD    plain grey, coloured caps  the classics
  NEBULA      bold colours and shapes    the loud, fun ones
The thin coloured stripe along each module's top shows its kind (blue for
reverbs, teal for delays and so on). Jacks are coloured by job: audio in
yellow, audio out green, CV blue; the red button is the X action.

On each module the big knob and the two small ones are its first three
settings, the switch and red light show whether it's on, and the three
small lights show how much sound is going through it. Adjusting an effect
pulls its module out of the case, with a little screen showing the
setting you're turning. New modules come from the catalogue, and your
patches are kept on the MEMORY module.

COMING FROM RACK, TACKLEBOX OR NIMBUS
SKIFF is the new name for RACK (Tacklebox and Nimbus before that). On its
first launch it copies your patches and settings across from the old rack
(or tacklebox, or nimbus) folder, so everything is where you left it. Once
it's working you can delete RACK.sh, RACK.sh.keys and the rack folder (and
any Tacklebox or Nimbus ones) from roms/ports.

CONTROLS
Pick an effect in the chain, then decide what to do with it.

In the chain
Left / Right        choose a slot
A                   menu: SETTINGS, CHANGE MODULE, MOVE, ON/OFF, REMOVE
                    (on an empty slot, A goes straight to the catalogue)
B                   effect on / off (tails ring out)
Down                adjust its settings
X                   tap tempo, or the effect's action
                    (Freeze: catch / let go, Infinite: hold / release)
L1 / R1             the tabs: CATCH / VISUAL

Adjusting settings
Up / Down           choose a setting
Left / Right        turn it (hold to sweep)
Y                   reset it to its default
B                   back to the chain

Moving an effect
Left / Right        carry it along the chain
A                   drop it here
B                   put it back where it was

Choosing a module (the catalogue)
Left / Right        walk along the modules (the list stops at each end)
Up / Down, L1 / R1  change the kind (reverb, delay ...)
A                   patch it in
Y                   favourite: a gold star goes on the module, and it
                    joins the FAVS tab, first along the top. Y again
                    takes it out. Favourites are remembered.
B                   close

Removing asks you to press A a second time, so nothing goes by accident.

Anywhere
L2 / R2             input trim
Start               mute / unmute
Select + L1 / R1    previous / next patch
Select + X          MEMORY (patches): A load, Y save here (and name it),
                    X surprise me, Select + Y rename, Select + B bring a
                    preset back, B back
Select + A          save over the current patch (press twice)
Volume buttons      volume
Select + B          input: auto / stereo / left / right / mono
Select + Y          output: ADAPTER / BRICK
Select + Up / Down  screen brightness (also the Menu button)
Select (hold)       show the controls, and what's connected
Select + Start      quit (it asks first if CATCH has a take you haven't saved)

STICKS AND WARP (Brick Pro, or any pad with two sticks)
Left stick         moves like the D-pad (hold to keep moving)
Right stick        WARP, like a Kaoss pad over the whole sound:
                   left slows it down like a tape winding down, right
                   speeds it up, up smears it into a wash, down darkens it.
                   Let go and it glides back to normal.
Click either stick hold the warp where it is; click again to let go
                   (a frozen STUTTER or SCRUB lasts as long as you hold it)
While you warp, a small pad at the top right shows the stick and the speed.

VISUAL
Press R1 in the rack to tab over to VISUAL (it used to be called VIEW):
thirteen geometric pictures that move with what you play. L1 (or B) tabs
back to the rack. The sound keeps going the whole time, and the effect chain doesn't change the pictures; they
follow the sound coming out. Each pitch range is measured against its own
recent loudest, so a quiet pad moves the picture as clearly as a loud one,
and silence leaves it sparse and still.

RASTER       scanlines lifted into rolling terrain by the sound
MANDALA      rings of stars turning in opposite directions
SPIROGRAPH   layered spirograph flowers; the note you hold sets the petals
TUNNEL       nested hexagons flowing toward you, twisting as it gets louder
LATTICE      a triangle grid rippling out from the centre
FLOWER       the flower of life, every circle breathing with its own range
POLYGONS     triangle to ten sides, nested, each growing with its range
LISSAJOUS    a grid of looping figures, one per range
HALO         a ring of spokes for the whole range of sound
HEX FIELD    a honeycomb whose tiles swell and light up from the middle
STRINGS      eleven strings swinging in their own shapes
CUBES        a little city of blocks rising with the sound
WEAVE        an endless maze of arcs that loosens into curls when it's loud

In VISUAL
Left / Right        style
Up / Down           colours: PRISM, EMBER, SEA, MOSS
A                   show / hide the info bar
Y                   DRIFT: every few minutes it eases to a new style and
                    colours by itself
L1 or B             back to the rack
Start, L2 / R2 and the Select combos work as usual.

Leave the rack alone for 3 minutes and SKIFF eases into VISUAL by itself; any
button brings the rack back. Change the minutes (or 0 for never) with
view_idle_minutes in controls.cfg. The style, colours and drift are
remembered.

Made to be easy on the eyes: nothing flashes. Every point of the screen can
only brighten or darken a little at a time, and so can every area of it,
however sudden the sound. Motion is slow, shapes that follow your notes change
gradually, styles and colours crossfade, and there are no large areas of
strong red. Even so, if you are sensitive to light or moving patterns, take
care, and stop if anything feels uncomfortable.

THE EFFECTS
Reverb      HALL        a deep, softly moving space
            SHIMMER     reverb that climbs into glowing octaves
            PLATE       bright, smooth studio shine
            BLOOM       a reverb that swells in slowly behind you
            SPRING      drippy, boingy amp-style spring tank
            INFINITE    X holds the reverb forever as a pad
            CATHEDRAL   a vast stone room with a long, dark tail
            CLOUD       a soft, swirling wash with no edges at all
            GHOST       reverse reverb that swells up into each note
            DARK        a reverb with a deep octave-down shadow
            CRYSTALS    backwards octave sparkles scattered into a reverb
Delay       TAPE ECHO   warm repeats on a wobbling tape loop
            REVERSE     plays what you just played backwards
            PING-PONG   echoes that bounce left and right
            BLUR ECHO   echoes that smear and melt into reverb
            MULTI-TAP   four echoes at once in rhythmic patterns
            PITCH ECHO  every repeat climbs or falls in pitch
            DUB ECHO    dark, gritty repeats; past 100% they feed on
                        themselves
            DUCK ECHO   echoes step back while you play and bloom out
                        when you stop
            CASCADE     harmonies that fall in one after another (X taps
                        the time)
            LAYERS      a long loop that builds up layers as each pass
                        fades and softens; X clears it
Modulation  CHORUS      lush three-voice ensemble
            TIDE        slow swells drifting across the stereo
            PHASER      slow, swirling sweeps
            TREMOLO     pulsing volume, from shimmer to throb
            FLANGER     jet-plane whoosh and metallic sweeps
            VIBRATO     wavering pitch, from gentle to seasick
            ROTARY      a spinning organ-speaker swirl
            ORBIT       the sound circles your head (best on headphones)
            ENSEMBLE    the thick, swirling ensemble of 70s strings
            FREQ SHIFT  moves every frequency by the same amount: bells,
                        ghosts, endless barber-pole spirals
            THROB       a lopsided, liquid uni-vibe pulse
            SPLIT TREM  lows and highs pulse in turn, like water (X taps it)
            SLICER      chops the sound in soft rhythmic patterns (X taps)
            PENDULUM    each new note swings side to side, then settles
Filter      DRIFT       resonant filter that wanders on its own
            VOWEL       makes the synth sing A, E, I, O, U
            ENVELOPE    a filter that opens the harder you play
            TILT EQ     one control from darker to brighter
            CUT         low and high cut: clear mud, tame fizz
            VACTROL     a low-pass gate: each note blooms, then mellows
            COMB        rings at a pitch, like a string or a metal tube
            S&H FILTER  jumps to a new random spot every step (X taps it)
            UNDERWATER  muffled and wobbly, with bubbles when you play louder
Texture     TAPE AGE    a worn cassette: wobble, warmth and hiss
            BITCRUSH    crunchy, low-fi digital grit
            VINYL DUST  an old record: crackle, pops and warp
            RADIO       a distant station fading under static
            WARMTH      gentle tube saturation: round and thick
            FUZZ        thick, woolly fuzz at a steady level
            OCEAN       a bed of waves and wind under you; FOLLOW lets
                        the sea rise with your playing
            HORIZON     moves the sound from close by to far away; WANDER
                        lets it drift by itself
            SEASONS     a year lasting minutes: bright, lush, dusty, still
Dynamics    SWELL       every note fades in like a bowed string
            COMPRESSOR  evens out the level for smooth pads
            GATE        silences hiss between notes (put it first)
            BREATH      slowly breathes in and out, or pumps (X taps it)
            SOFTEN      rounds off attacks so plucks turn into pads
            LIMITER     a ceiling nothing goes over; DRIVE pushes into it
Strange     FREEZE      X catches the sound and holds it forever
            RESONATOR   four tuned strings ring with your sound
            GRAINS      scatters the sound into a swarm of particles
            RING MOD    metallic, bell-like tones
            SMEAR       smears notes into each other like wet paint
            DOPPLER     the sound passes by you like a train
            STUTTER     catches slices and repeats them: glitches
            HARMONY     adds voices a fifth, octave or third away
            SUB OCTAVE  a deep drone an octave beneath
            CHOIR       turns the synth into ghostly voices
            STRETCH     slows what you played into a vast, endless smear
            MEMORY      moments from the last minute drift back
            WHALE       slow gliding pitch bends, like whale song
            PRISM       moves and spreads the sound's frequencies
            DRONE BED   hold a note and it hums it back as a drone that
                        stays when you stop, until you settle on another
            MICRO LOOP  X catches the last moment as a small loop, at
                        half speed or backwards if you like (just switched
                        on, it waits until it has heard enough)
            ARPEGGIO    steps your sound through octaves and fifths (X taps)
            BRAKE       X slows the sound to a stop like old tape; X again
                        spins it back up
            SHADOW      a second synth voice that follows your notes
            SYMPATHY    strings that tune themselves to what you've played
            REPLY       answers your last phrase when you stop playing
            SHEPARD     a sound that seems to rise (or fall) forever

PATCHES
100 patch slots. Slots 1-50 are ready-made presets, each a full chain of
three or four effects, all levelled to the same loudness so switching
doesn't jump in volume. 31-40 show off the newer effects, and 41-50 are
chains that turn into quite different things depending on what you play
into them. Slots 51-100 are yours. A * after the patch name
means you've changed something since loading it.

Saving: in the patch list pick a slot and press Y. If there's a patch in that
slot it asks first: Y again replaces it. A keyboard opens with a
name ready: the D-pad moves, A types, B deletes, Start (or DONE) saves,
Y cancels. Select + Y on a saved patch renames it.

Surprise me: press X in the patch list for a random chain of three or four
effects in a sensible order, levelled like the presets. Press X again for
another; Y saves one you like. The list moves to the first empty slot for it,
so it never lands on a patch you have. Until saved it shows as NEW at the top,
even after quitting and starting again.

Bringing a preset back: if you've saved over one of slots 1-50, pick it in the
patch list and press Select + B. The preset returns, and your patch moves to
the first empty slot, so nothing is lost.

If you had saved your own patches into slots that now hold presets (1-50),
they are moved up to 51 and beyond (SKIFF tells you where when it starts)
and the presets take their place. Nothing of yours is deleted.

Patches live in patches.txt (plain text, safe to back up). SKIFF also
remembers exactly where you left off in state.txt.

SETTINGS
controls.cfg: buffer size (lower = less delay), audio devices, buttons,
how long before VISUAL comes on by itself, and the volume pop-up.

VOLUME CUE
When you use the Brick's volume buttons, a small volume bar pops up at the
top and fades away, like the one in Knulli's menus. Knulli handles those
buttons itself, so SKIFF watches the volume instead; skiff-log.txt notes
which volume it found to follow. Turn it off with volume_popup = 0 in
controls.cfg.
With the output on ADAPTER the system can't turn the sound down, so SKIFF
does it itself with the same buttons (20 steps, shown as VOL at the top).
It turns the adapter's own volume all the way up, so these buttons are the
only volume, and it puts the adapter's volume back when you switch to BRICK
or quit. Every launch starts at half.
The battery level shows at the top right (+ while charging, amber when low).

OUTPUT
Select + Y switches between ADAPTER (headphones, a speaker or a recorder)
and BRICK (its own speaker). SKIFF remembers the choice. If the adapter is
unplugged it falls back to the speaker, and goes back to the adapter when it
returns.

INTO AN IPAD OR A RECORDER
Stay on ADAPTER and turn the volume buttons up until the input meter on the
iPad or recorder looks right. Unplug headphones first: full is loud. SKIFF
has a soft limiter, so it never clips.

Cables: the adapter's headphone jack carries a stereo line signal. A
recorder's 3.5 mm LINE IN takes it directly. An iPad needs a real line or
instrument input, such as a USB-C audio interface; a headset-style mic
adapter (a plug with four rings) expects a much quieter signal, is mono,
and will distort.

Hum: if you hear a hum or buzz, it's usually from both devices being on
chargers. Run the Brick on battery, or put a ground-loop isolator (a small,
cheap plug-in) between the two.

If something's wrong, send skiff-log.txt from this folder.

THE TABS
SKIFF has three tabs, shown along the bottom of the screen:
  CATCH   RACK   VISUAL
L1 and R1 move between them: from the rack, L1 goes to CATCH and R1 to
VISUAL; the other shoulder brings you back. MENU changes the brightness.

CATCH (in progress)
CATCH records a sound with a mic in the adapter and saves it as a sample. Press L1 in the
rack to tab over to it. While CATCH is open the rack goes quiet and the live
input rests.
Before and while recording:
  A           record; A again stops (up to 60 seconds)
  Y           listen on headphones: dry, then through effects, then off
  L2 / R2     the mic's gain, 0 to +24 dB
  L1          low cut: off, RUMBLE, WIND
  Left/Right, Up/Down   while listening through effects: patches, surprises
  Select (hold)  a guide to the buttons, for whatever you're doing
With a take:
  A           after recording: play the take / stop
  Y           after recording: flip the tape
  L2 / R2     after recording: tape speed, slower / faster
  L1          after recording: backwards / forwards
  Start       save what you're looking at
  X           clear the take, ready for a new one: A records it (if this
              one isn't saved dry, press X twice)
  R1 or B     back to the rack (the take is kept until you clear it)
After recording, the take is a tape with two sides:
  SIDE 1 (blue) is the take as you recorded it, DRY.
    Up / Down   choose the IN or OUT marker
    Left/Right  slide that marker (hold to go faster)
  SIDE 2 (violet) is the same take through EFFECTS.
    Left/Right  previous / next patch (hold to keep going)
    Up          a surprise: a random chain (again for another)
    Down        back to the one before
The side you're looking at is the one you hear and the one Start saves: the
big line at the bottom says which. If the take is playing when you flip back
to side 1, it carries on dry, so you can compare the two.
Unless you're listening, nothing plays while recording, so there's no feedback.
With no gain and no low cut a take keeps the level it was recorded at (the
waveform is zoomed to fill the screen, but the sound isn't changed). Plug a
mic with a plain 3.5 mm plug into the adapter's pink jack and headphones into
the other. CATCH uses only this mic, not the
Brick's built-in one.

CATCH looks like a tape recorder in the rack's case. The reels turn while it
records or plays, and the tape winds from left to right: when the right reel
is full, the 60 seconds are up. The needle shows the mic, or the take while it
plays. At the top, the lamp for the side you're on is lit, DRY or EFFECTS. A
green light on a lamp means that version is on the card; on EFFECTS it goes
by the patch you're on, so you can see which ones you've already saved.

THE LOOK-BACK
While the screen says READY, CATCH always holds the last 5 seconds, and every
recording starts with them. So when you hear something good, press A: you
already have it. IN is put where you pressed A, so the take starts where you'd
expect; slide IN left and what came before is there, shown in grey. Press A
twice, within a second, and you get just what came before. Clearing a take
starts the 5 seconds again.

LISTENING
Y lets you hear the mic on headphones, before and while recording. Y again
puts it through the effects: the rack, any patch, or a surprise, with WARP on
the right stick. You can change them while it records. The recording itself is
always dry, so nothing is lost: when you stop, it plays through the same
effects, on side 2, and Start saves it that way. Flip to side 1 for the dry
one. WARP moves you made while recording aren't kept; make them again as side
2 saves. After you clear a take you go on listening as you were.
HEADPHONES ONLY, and turn the volume down before you put them on. A speaker in
the adapter would feed back into the mic and howl, so listening is off each
time you open CATCH, and if the sound is flat out for 2 seconds it stops
itself. It needs the output set to ADAPTER (in the rack, Select + Y).

GAIN AND LOW CUT
Gain makes quiet places louder, in your ears and in the take. It brings the
mic's hiss up too, so moving closer is always better. A take is never pushed
into distortion: if its loudest moment has no room, the whole take gets less
gain. RUMBLE takes out thumps and handling noise (below 80 Hz), WIND takes out
more (below 160 Hz). They're part of the take as they're set when you stop,
and can't be undone afterwards, so leave them off unless you need them.
TOO LOUD means the mic's signal was too strong and distorted; gain has nothing
to do with it, only distance helps. Those moments are red in the take.

TRIMMING
On side 1, two markers sit at the take's edges: IN and OUT. Up / Down picks
one (it turns orange) and Left / Right slides it. What's outside them goes
dim; A plays just the part between them, so you can set them by ear. The
take itself is never cut, so a marker can always slide back out. Moving a
marker makes it a new sample, so Start saves it as a new file.

SAVING
Start saves the take (just the part between the markers, with a tiny fade
at each end so it never clicks) as a WAV (mono, 24-bit, 48 kHz) in a CATCH folder at
the top of the SD card, named by the date and a number, like
catch_1214_01.wav (December 14, the first of the day). Nothing is ever saved
over. The screen shows SAVED (green) once it's on the card. To bring takes
to an iPad or computer: turn the Brick off first, then take out the card
and open the CATCH folder in Files.

TAPE SPEED
L2 and R2 slow the take down or speed it up, and the pitch goes with it like
real tape: 1/4, 1/3, 1/2, 2/3, 3/4, normal, 1.5 and 2 times. Each step is a
musical one; half speed is exactly an octave down. L1 runs it backwards. If
the take is playing it glides to the new speed, like a hand on the reel, and
the reels follow. It works on both sides, so the effects get the slowed
sound. The length at the top is how long it will be once saved: 10 seconds at
1/4 is 40. Start saves it at that speed, with the speed in the name, like
catch_1214_01_half.wav or catch_1214_01_half_rev_fx07.wav. Each speed saves
as its own file and the take itself never changes. X only warns if the take
hasn't been saved dry at any speed. A new take starts at normal speed.

EFFECTS ON A TAKE
Y flips to side 2 and plays the take through your rack; Left / Right tries
other patches. The screen shows the patch, and each effect in it in order,
with a light for the sound coming out of it. Your rack is one of the stops,
right after the patch it came from, so Right then Left brings you back to it.
If your rack has nothing switched on, it starts with the next patch instead.
Trimming is done on side 1: flip back with Y, and your patch is still there
when you return. ECHOES RINGING means the take has ended but its echoes
haven't. Each play starts the effects fresh. Your own rack is put back when
you leave CATCH (unless a surprise took its place, see below). To keep working on a patch you liked, note its number and
load it in the rack. The X button of an effect (FREEZE, LOOP...) can't be
pressed in CATCH, where X clears the take.

SURPRISES ON A TAKE
On side 2, Up rolls a random chain, the same kind as Surprise me in the patch
list, and plays the take through it. Down goes back one, in case you rolled
past a good one; Up then goes forward again before rolling anything new.
Start saves the sample with the surprise's name on the end of the file name.
A surprise takes your rack's place: when you leave CATCH, the last one you
were on is in the RACK, marked NEW. To keep it as a patch, hold Select and
press X, then press Y: it's already on an empty slot. To get your own rack back instead, press
Down until YOUR RACK shows before you leave CATCH.

SAVING WITH EFFECTS
On side 2, Start plays the take once, from IN to OUT, and records
what comes out of the effects. That takes as long as the sound does. When the
take ends it keeps listening until the echoes have faded (about 3 seconds of
silence), 15 seconds at most; a drone that never stops is faded out over the
last 3. It saves a stereo WAV (24-bit, 48 kHz) beside the dry one:
  catch_1215_01.wav        the dry take
  catch_1215_01_fx07.wav   the same take through patch 07
  catch_1215_01_rack.wav   the same take through your own rack
  catch_1215_01_amber_lantern.wav   through a surprise called AMBER LANTERN
The dry take isn't changed, and you can save it through as many patches as you
like. The same patch twice becomes ..._fx07_2.wav. WARP (the right stick) is
recorded too, so you can play it while it saves. The volume buttons only
change what you hear, not the file. B (or A, X, Y, Start, L or R) cancels, and
then nothing is saved.

MIC TEST (for CATCH)
SKIFF MIC TEST checks the Brick's built-in mic, nothing else. Unplug the
adapter, start SKIFF MIC TEST from Ports, and follow the screen: about one
second to settle, 3 seconds of quiet, then 8 seconds of making sound (talk,
hum, clap, tap). Nothing plays back, so there's no feedback. It writes two
files into the skiff folder: mictest.wav (exactly what the mic heard) and
mictest-report.txt (speed, channels, levels, background hiss). SKIFF itself
is unchanged.
