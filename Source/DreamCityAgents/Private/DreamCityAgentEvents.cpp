// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAgentEvents.h"

namespace DreamCity::Tags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Event, "DreamCity.Event", "What happens to a Dream City's agents.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VehicleHit, "DreamCity.Event.Vehicle.Hit", "A vehicle of the traffic hit by something moving.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VehicleTaken, "DreamCity.Event.Vehicle.Taken", "A vehicle taken by a player.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VehicleUnparked, "DreamCity.Event.Vehicle.Unparked", "A parked car knocked out of its spot.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PersonHit, "DreamCity.Event.Person.Hit", "Someone of the crowd hit.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PersonHitStagger, "DreamCity.Event.Person.Hit.Stagger", "Someone of the crowd brushed, staggering.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PersonHitKnockDown, "DreamCity.Event.Person.Hit.KnockDown", "Someone of the crowd knocked down.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PersonHitThrown, "DreamCity.Event.Person.Hit.Thrown", "Someone of the crowd thrown.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PersonDodged, "DreamCity.Event.Person.Dodged", "Someone of the crowd running out of the way.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TrainArrived, "DreamCity.Event.Train.Arrived", "A train standing at a station.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(TrainDeparted, "DreamCity.Event.Train.Departed", "A train leaving a station.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(RoundReset, "DreamCity.Event.Round.Reset", "The city's clock started again at a new round.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VehicleHonk, "DreamCity.Event.Vehicle.Honk", "A vehicle sounding its horn.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PersonFled, "DreamCity.Event.Person.Fled", "Someone of the crowd running from something.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PersonArrived, "DreamCity.Event.Person.Arrived", "Someone of the crowd come where their behaviour sent them.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(VehicleArrived, "DreamCity.Event.Vehicle.Arrived", "A vehicle come where its behaviour sent it.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Decide, "DreamCity.Decide", "A question a Dream City agent's behaviour is asked.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DecideTurn, "DreamCity.Decide.Vehicle.Turn", "Which way a vehicle goes through the junction ahead.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DecideWay, "DreamCity.Decide.Person.Way", "Which way someone goes on at the end of a walkway.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DecideCross, "DreamCity.Decide.Person.Cross", "Whether someone steps onto the road now.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DecideTakeHit, "DreamCity.Decide.Person.TakeHit", "How someone takes a hit.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DecideDodge, "DreamCity.Decide.Person.Dodge", "Whether someone runs from what comes at them.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(DecideStop, "DreamCity.Decide.Train.Stop", "What a train does at the station it comes to.");
}
