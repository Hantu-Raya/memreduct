# Update the tray icon only when it changes

The original sends the icon's tooltip to the taskbar every second, so that the text is always fresh. Each update made the taskbar do about 50 times more work than the app itself, for a text nobody was reading.

Now the icon is sent when its number or colour changes, and the tooltip is refreshed while the pointer is on it. This was measured with a taskbar replacement; Explorer's own taskbar may cost less per update. The price: a change of one percent can take 30 seconds to appear on the icon, a larger one 5 seconds. A change of colour takes at most 5 seconds. The window always shows exact numbers.

## Considered options

- Update every 5 seconds. Simple, but it still costs a fifth of the original and shows an old text on hover.
- Rely only on the taskbar's hover message. Taskbar replacements do not send it, so the app also looks where the pointer is.
