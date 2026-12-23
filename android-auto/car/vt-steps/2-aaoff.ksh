# Stops the installed Android Auto until the next MMI start: it holds the screen layer our comparison player needs.
mkdir -p $A; > $A/stop
( echo quit; sleep 1 ) | $H/aakeys 2>&1
i=0; while runs "aa-hu --"; do i=$((i + 1)); [ $i -gt 12 ] && stopit "Android Auto does not end"; sleep 1; done
echo "RESULT: Android Auto is off until the MMI restarts"
