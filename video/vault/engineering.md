# Engineering

## Weekly release

1. On Monday at noon, freeze the list of changes and write the note for shops.
2. On Monday afternoon, two people try the changes on the slowest laptop we own.
3. On Tuesday at seven, release to ten shops that agreed to go first.
4. At nine, if their bookings look normal, release to everyone.
5. Stay close until noon. Anyone can roll back without asking.

## Principles

Boring tools, few of them. A new dependency needs a reason that still holds in two
years. We delete code when a feature goes, in the same week, because later never comes.

## Offline mode

The calendar keeps the current day and the next one on the device. Changes made
offline are sent when the connection returns. If two people changed the same booking,
both versions are shown and the shop picks one. We never choose silently.

## Backups

A full copy every night and a running log during the day, kept in two regions for 35
days. On the first Monday of each month we restore one into an empty system and open
a real calendar from it. A backup nobody has restored is only a hope.

## Speed

The calendar must open in under a second on a five-year-old laptop. We measure it on
every change. When it gets slower we stop and fix it before adding anything else.
