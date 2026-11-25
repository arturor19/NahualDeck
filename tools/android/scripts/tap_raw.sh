D=/dev/input/event4
sendevent $D 3 57 100
sendevent $D 3 53 $1
sendevent $D 3 54 $2
sendevent $D 3 48 20
sendevent $D 1 330 1
sendevent $D 0 0 0
sleep 0.15
sendevent $D 3 57 -1
sendevent $D 1 330 0
sendevent $D 0 0 0
