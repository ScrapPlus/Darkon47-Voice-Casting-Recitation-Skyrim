# Voice Casting - Recitations changelog

## 1.4.0
- **Five new recitations**, and every recitation is now balanced against how long it takes to read
  aloud (about two words a second), since you give up casting for that long and the fight may be
  over by the time you finish:
  - **Wind's Reach** (about 12 s): three times the area and range, a little stronger.
  - **Patience** (about 20 s): a quarter of the magicka cost, four times the skill experience.
  - **Vigil** (about 25 s): effects last eight times as long. For wards, armours and summons.
  - **Ad Infinitum** (about 30 s): the spell is cast twenty times over, each at a quarter of the
    cost. A concentration spell gains nothing from it.
  - **Litany** (about a minute): twenty times as strong, four times as long, three times the area.
    Every part read counts in full, so a reading cut short still pays its share.
- **The Tell-Tale Heart** is now just its first paragraph (about 40 s, was about 1 min 30 s), at the
  same strength. **The Storm Oath** is a little shorter and stronger (4x, was 3x).
- "Times cast" now goes up to 40.
- A character whose recitations were changed in game keeps them: "Use the mod's recitations again"
  brings in the new ones.

## 1.3.0
A cleaner settings page (Voice Casting's MCM, Add-ons, or its Magelight / Prisma UI page).
- **Write and edit recitations in game** (Voice Casting 0.11.0's Magelight / Prisma UI page):
  "Write a new one" takes a whole passage, with a name of its own; a selected recitation's text can
  be changed and saved (the reading starts over). A text that came with a mod is saved as a copy
  (`<name>_edited.txt`); the original stays. In the MCM, only short texts can be edited this way.
- **Rename a recitation** ("Name"); what a character has learned goes with it.
- Your recitations first; select one to edit it on the right, where it is marked "editing".
- Clearer names: "Strengthens" (the next spell you voice-cast, or one spell), "Reward curve",
  "Pause before it lapses", "After that pause, the reading is Kept / Set aside / Lost", "Words to
  resume", "Words to start over", "Risky below", and the text file it reads.
- "Who can use it" says who can use it right now, and each limit reads as what it does; what is
  set is listed under it with Remove.
- Starting a reading over, deleting a recitation and going back to the mod's settings ask first.

## 1.2.0
Needs Voice Casting 0.9.6 or later (0.10.0 recommended).
- **Your settings stay in your save.** Changes made in the MCM are kept for that character only.
  The mod's file is never rewritten, so its notes stay and an update can't lose your changes. A
  new character starts from the mod's recitations. "Back to the mod's settings" undoes this
  character's changes (text files you added stay in the folder).
- **Other mods can add recitations** by dropping their text and a .json into the
  VoiceCastingRecitations folder, with no need to edit this mod's file.
- **More ways to get a recitation:** learned for good from a perk, or usable only while an item
  is carried or worn or a perk is held.
- A recitation that is switched off is no longer taught by picking up its item.

## 1.1.0
Needs Voice Casting 0.9.6 or later.
- **A settings page in the MCM** (Voice Casting, Add-ons, Recitations): edit every recitation and
  see how much of each you have read.
- **Add a recitation in game** from a text file in the folder, from typed or pasted text, or from
  a book you carry (saved as a new text file).
- **Choose what it charges:** one spell, whatever is in your right or left hand, or the last spell
  you voice-cast.
- **Recitations can be earned.** One can be taught by picking up an item, need a perk, or lend
  part of its power to every cast by itself while an item is worn or carried or a perk is held
  ("autoShare").

## 1.0.0
First release. Needs Voice Casting 0.9.4 or later (0.9.5 or later for stronger and longer
casts to take effect).
- Read a passage aloud in cast mode, then cast: the more of it you read, the stronger that cast.
  A passage of any length is heard in short chunks, each counting once, in any order, with pauses
  wherever you like.
- Each recitation sets its full-strength cast (magnitude, duration, area, range, cost, number of
  casts, experience), how reading part of it scales (curve, minimum, or only the whole text
  counts), and what happens after a silence: keep the reading, pause it until you say its resume
  words, or forget it. Restart words throw a reading away.
- Optional mishaps: casting with too little read can fail and lose the reading.
- Ships with two: the opening of Poe's "The Tell-Tale Heart" (up to ten times the magnitude;
  pauses after a minute, "the heart beats" resumes) and a short storm oath (all or nothing).
