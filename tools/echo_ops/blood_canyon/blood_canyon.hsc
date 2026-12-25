; Echo Ops - Blood Canyon playtest level
; In the console:  set bc_waves false     stops new Covenant from coming
;                  ai_erase_all           clears every AI

(global boolean bc_waves true)
(global short bc_wave 0)

(script startup blood_canyon
	(ai_allegiance player human)
	(ai_allegiance human player)
	(sleep 300)
	(ai_place patrol)
	(sleep_until (<= (ai_living_count patrol) 1) 30)
	(ai_place base)
	(set bc_wave 1)
)

; once a wave is down, the next comes fifteen seconds later
(script continuous blood_canyon_waves
	(sleep_until (and bc_waves (> bc_wave 0) (<= (+ (ai_living_count patrol) (ai_living_count base)) 0)) 30)
	(sleep 450)
	(if bc_waves
		(begin
			(garbage_collect_now)
			(set bc_wave (+ bc_wave 1))
			(ai_place patrol)
			(ai_place base)
			(if (<= (ai_living_count marines) 1) (ai_place marines))
		)
	)
)

; the Covenant know where the fight is, so a wave does not wait at the blue base
(script continuous blood_canyon_hunt
	(sleep 600)
	(ai_magically_see_players patrol)
	(ai_magically_see_encounter patrol marines)
	(ai_magically_see_encounter marines patrol)
)
