var objs = {	killThief:"Kill the thief", 
				arenaSprint:"ARENA SPRINT!", //make sure includes arrow picture so we know what's up. Timed. Reappears in same spot yo.
				motor:"Get and use a motor", 
				ladder:"Get and use a ladder", 
				invisible:"Get and use the smoke", 
				starfish:"Kill a starfish and use its spring",
				killEnemy:"Demolish Enemybot <img src=\"images/faces/badface.png\">"};
var objKeys2 = Object.keys(objs);
objKeys2.splice(objKeys2.indexOf("killEnemy"),1); 
var objectiveFound = false;
var objStarts = {};
var objTimes = {};

var activeObjs2 = {};
var objRotations = 5;
var objDuration = 1000;
var objSpacing = gridWidth;
var objStartX = 200;
var objStartY = 20;
var objWindow = document.getElementById("objectiveWindow");
var objTxt = document.getElementById("objectiveText");
var selectedObj;
var firstObj = true;
var minObjDelay = 5;
var maxObjDelay = 10;
var objFadeDur = 1000;
var objDelay = 0;

function newObjective() {
			objTxt.innerHTML = "OBJECTIVE: " + selectObjective();
    		objWindow.hidden = false;
			paused = true;

			if(firstObj)
				firstObj = false;
			else{
				gameGrid[land.objX][land.objY] = 1;
				land.objImg.opacity = 0;
				objDelay = Math.round(Math.maybeSeededRandom(minObjDelay, maxObjDelay));
			}
}


function selectObjective(){

	
	if(firstObj){
		selectedObj = "killEnemy"
	}
	else{
		selectedObj = land.obj;
	}
	var ObjText = objs[selectedObj];
	
	
	return ObjText;
}

function confirmObj(){
	objStarts[selectedObj] = gameTime;
	objTimes[selectedObj] = 0;

	var myImg = document.getElementById(selectedObj+ "Obj");
	myImg.style.opacity = "1.0";
	
	var myText = document.getElementById(selectedObj+ "ObjText");
	myText.style.color = "white";
	myText.innerHTML = "0";
}


function initObjs(){
	var objBackground = document.getElementById("objectiveBackground");
	objBackground.hidden = false;
     objBackground.style.width = (clientWidth / 3) + "px";
     objBackground.style.left = (clientWidth * (2/3)  ) + "px";
     objBackground.style.height = (gridHeight * 1.5) + "px";
     objBackground.style.top = (gridHeight * (1 / 2) ) + "px";
     objBackground.style.fontSize = parseFloat(objBackground.style.fontSize) * (gridHeight / defaultGridHeight) + "px";
	 objBackground.style.pointerEvents = "none";


    var objKeys = Object.keys(objs); 
	for (var obj = 0; obj < objKeys.length; obj++) {
  		var myImg = document.getElementById(objKeys[obj] + "Obj");
  		myImg.hidden = false;
     	myImg.style.position = "fixed"
     	myImg.style.opacity = "0.2";
     	myImg.style.width = gridWidth + 'px';
     	myImg.style.height = gridHeight + 'px';
     	myImg.style.left = clientWidth - (gridWidth * ((obj + 1) + 0.75)) + 'px';
     	myImg.style.top = gridHeight * 0.5 + 'px';
     	myImg.style.pointerEvents = "none";
     	
     	var myText = document.getElementById(objKeys[obj] + "ObjText");
     	myText.style.position = "fixed"
     	myText.style.zIndex = 1;
     	myText.style.left = clientWidth - (gridWidth * ((obj + 1) + 0.5)) + "px";
     	myText.style.top = gridHeight * 1.2 + "px";
		myText.style.fontSize = (parseFloat(window.getComputedStyle(myText).fontSize) * (gridHeight / defaultGridHeight) ) + "px";
     	myText.style.pointerEvents = "none";



	}
}



/*function animateObjToMenu(objImg){
		finalX = ((objStarts.length - 1) * objSpacing) + objStartX;
		finalY = objStartY;
	
			objImg.animate('angle', makeAnimateString(360 * objRotations), {
	       duration: objDuration
			});
		objImg.animate('scaleX', 0.5, {
				duration: objDuration
			});
		
		objImg.animate('scaleY', 0.5, {
				duration: objDuration
			});
		
		objImg.animate('left', finalX, {
				duration: objDuration
			});
		
		objImg.animate('top', finalY, {
				duration: objDuration
			});
	
	
}*/


function killEnemyObj(){
	
	
	
	if(objStarts["killEnemy"] !== undefined){
		document.getElementById("killEnemyObj").src="images/faces/badfaceDead.png"
		achievedObjective("killEnemy");
		animateObj();
		gameGrid[land.objX][land.objY] = "obj";

	}
	
	
}

function mkObjImg(x, y, scale){
		var img = new fabric.Image(document.getElementById("objective"), {
			left: x,
			top: y,
			originX: 'center',
			originY: 'center',
			width: gridWidth * scale,
			height: gridHeight * scale,
			angle: Math.maybeSeededRandom(0,360)
		});
		img.selectable = false;
		return img;
}

function updateObjs(){
	objDelay -= 0.1;
	if(objDelay == 0){
		animateObj();
		grid[land.objX][land.objY] = "obj";
	}
	
	for(var obj in objStarts){
		var timeGap = Math.round(gameTime - objStarts[obj]);
		if(timeGap > objTimes[obj]){
			var myText = document.getElementById(obj + "ObjText");
			myText.innerHTML = timeGap;
			objTimes[obj] = timeGap;
		}
		
	}
}

function animateObj(){

	land.objImg.animate('opacity', 1, {
        duration: objFadeDur
	});

	
};


function achievedObjective(objName){
	
	var myImg = document.getElementById(objName+ "Obj");
	myImg.style.opacity = "0.8";
	
	var myText = document.getElementById(objName+ "ObjText");
	myText.style.color = "gold";

	delete objTimes[objName];
	delete objStarts[objName];
}