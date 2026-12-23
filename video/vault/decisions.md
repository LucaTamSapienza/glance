# Decisions

One entry per choice someone could question later.
Newest first.

## We moved to one weekly release

We used to ship whenever something was ready, even
on a Saturday morning, with a queue of customers at
the counter. Tuesday is the quietest day in the
shops. Since May we release once a week, on Tuesday
morning, with a short note in the app. Urgent fixes
still go out the same day. See [[engineering]] for
the steps.

## We dropped the free plan

Free shops opened 61% of support tickets and only 2%
of them ever paid. Answering them took two days a
week from the people who fix bugs. On 12 March we
replaced the free plan with a 30-day trial that
needs no card. Existing free shops kept their data
and had 90 days to choose a plan. Trials now convert
at 14%, and the support queue is half as long. The
current plans are in [[pricing]].

## We said no to a parts marketplace

Three suppliers asked us to sell parts inside the
app. It would have made money sooner, but shops
trust us because we do not push a brand. We let them
import a price list from any supplier instead. We
will look again when a third of shops ask for it.

## Reminders go by text message first

Email reminders were opened by 38% of riders, text
messages by 94%. Texts cost us more, so each plan
includes a monthly amount and shops can buy more.
Email stays as the fallback when a number is missing
or a message fails.

## We keep one calendar per shop

Large shops asked for one calendar per mechanic. In
tests, the front desk lost track of which calendar
was full. We kept one shared calendar and added
colours for each mechanic. Two shops left over this,
and eleven said it was why they stayed.

## We store times in the shop's own time zone

We first stored everything in one time zone and
converted on screen. The change to summer time moved
212 bookings by an hour. Every booking now keeps the
local time and the zone it was made in. The full
story is in [[incidents]].

## We stayed a web app

A native app would have been nicer on a tablet, but
the shops we visited run anything from a new laptop
to a ten-year-old desktop. One web app reaches all
of them, works offline for a day, and lets a small
team ship once instead of three times.
