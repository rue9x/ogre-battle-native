New Item: adds item 201, NEW SWORD (a weapon: str +11, int -3, physical resistance +5, value 1234, with a description; `like` 1 =
it is equipped like item 1) and item 202, NEW HEAL (a consumable; `like` 166: used from the ITEMS menu it does what HEAL does),
and puts them first in the shop list of stage 1. Original rows are not touched. See it: start stage 1 and open a town shop
(the price shows as 12340; Select shows the description), or put item 201 in the army with an events mod
(`give_item C9`, see docs/EVENTS.md and docs/MODDING.md "New items"), then open ITEMS in the map menu: the name shows,
and a unit that has it equipped gets the strength and intelligence bonus. No game data is included.
