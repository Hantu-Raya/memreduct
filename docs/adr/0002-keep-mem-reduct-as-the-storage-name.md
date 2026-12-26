# Keep "Mem Reduct" as the storage name under the display name "Mem Reduct++"

The fork is shown as "Mem Reduct++", but its settings folder and autorun entry are still named "Mem Reduct", and the short name `memreduct` is unchanged too. This lets the fork replace an installed Mem Reduct in place and keep the user's settings and autorun. Renaming them now would lose both for existing users.

The cost is two different names for one app, and a shared identity with upstream: the two cannot run side by side, and starting Mem Reduct++ while the original runs only brings up the original's window. That needed its own fix, because at first the fork looked for its new window name and exited silently.
