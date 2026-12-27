"use strict";


var attemptCounter = 0;

var retreatProb = 0.9;
var reverseProb = 0.8
var goRoundProb = 0.1;

var minStopTime = 5;
var maxStopTime = 20;


class Climber extends Enemy {

		

		getOtherRobot() {
			return player;
		};
		
		
		
		constructor(myX, myY, facing){
			super(myX, myY, facing);
			this.born = true;
			this.makeGrid();
			this.readyToMove = true;
			this.inside = false;
			this.enter();
			this.rotProbability = 0;
			this.adjustedRotationLast = false;
			this.awaitingContact = 0;
			this.regainedContact = false;
			
			
			//if within scaredDistance of me will normally run, attackProb will attack instead
			this.scaredDistance = 20;
			this.attackProb = 0.1;
		};
		
		makeGrid(){
			this.heartX = 2;
			this.heartY = 1;
			
			this.addPiece(1,0,"knife");
			this.addPiece(1,1,"wall");
			this.addPiece(1,2,"knife");
			this.addPiece(2,0,"knife");
			this.addPiece(2,1,"heart");
			this.addPiece(2,2,"knife");
			this.addPiece(3,1,"wall");
			this.addPiece(4,1,"ladder");
			this.ladder = this.grid[4][1];
			this.totalNumBlocks = 8;
		
		}
		
		
		leaveGrid(){
			if(intermediate)
					this.willLeaveGrid = true;
			else{
					this.hasLeftGrid = true;
					this.inside = false;
					this.enter();
			}	
		};

		
		findWall(){
			if(this.awaitingContact == -1)
				return;
			else if(this.awaitingContact == 0){
				this.savedMovX = this.movX;
				this.savedMovY = this.movY;
				this.movX = this.ladder.pointX;
				this.movY = this.ladder.pointY;
				this.awaitingContact = 1;
			}
			else
				this.awaitingContact = this.awaitingContact + 1;


			//rotate into wall
			if(Math.maybeSeededRandom(0,1) < this.awaitingContact / 5.0 ){
				this.awaitingContact = -1;

				if(this.ladder.myX > this.heartX){ //ladder on right
					if(this.savedMovY != 0)
						this.rotation = this.savedMovY;
	
				}
				else if(this.ladder.myX < this.heartX) {
					if(this.savedMovY != 0)
						this.rotation = -this.savedMovY;
	
					
				}
				
				if(this.ladder.myY > this.heartY){ //ladder underneath
					if(this.savedMovX != 0)
						this.rotation = this.savedMovX;
	
				}
				else if(this.ladder.myY < this.heartY){
					if(this.savedMovX != 0)
						this.rotation = -this.savedMovX;
	
					
				}
				
				if(this.rotation != 0)
					this.rotateAndExtract();
			}

		}

		
		enter(){
			
			this.area = null;
			this.justClimbedIn = true;
			this.movX = 0
			this.movY = 0
					
			var dir = Math.floor(Math.maybeSeededRandom(0,4));

			//var dir = 1; //TODO 21/06
			
			
			var rotation = dir - this.facing;
			
			if(rotation < 0)
				rotation += 4;
			
			this.rotation = 1;	
			for( ; rotation > 0; rotation --){
				this.rotate();
			}
			this.rotation = 0;
			
			if(dir == 0){ //entering from left
				this.movX = 1
				this.myX = 0 - this.maxX - 1;
				this.myY = Math.floor(Math.maybeSeededRandom(2 - this.minX,numPiecesY - this.maxY - 2));
			}
			else if(dir == 1){  //entering from top
				this.movY = 1;
				this.myY = 0 - this.maxY - 1;
				this.myX = Math.floor(Math.maybeSeededRandom(2 - this.minY,numPiecesX - this.maxX - 2));
				//this.myX = 20; //TODO 21/06
			}
			else if(dir == 2){  //entering from right
				this.movX = -1
				this.myX = numPiecesX + 1;
				this.myY = Math.floor(Math.maybeSeededRandom(2 - this.minY,numPiecesY - this.maxY - 2));
		
			}
			else if(dir == 3){  //entering from bottom
				this.movY = -1
				this.myY = numPiecesY + 1;
				this.myX = Math.floor(Math.maybeSeededRandom(2 - this.minX ,numPiecesX - this.maxX - 2));
		
		
		
			}
			
			
			//20/04 TODO
			
			this.rotation = 0;
			
			this.ladder.climbX = NaN;
			this.ladder.climbY = NaN;
			this.climbing = null;
			
			//this.repositionGroup();
			
			this.hasLeftGrid = false;
			

		}
		
		respondToClimbedIn(){
			
			this.inside = true;
			if(this.movX != 0){
				this.movY = (Math.floor(Math.maybeSeededRandom(0,2)) * 2) - 1;
				this.movX = 0;
			}
			if(this.movY != 0){
				//this.movX = (Math.floor(Math.maybeSeededRandom(0,2)) * 2) - 1;
				this.movX = -1; //#TODO 21/06
				this.movY = 0;
			}
			
			
			//this.movX = -1;
			

		}
		
		reactToPlayer(){
					//if ladder to left/right side then retreat behind wall if player close on left/right
			var playerDisWall = Math.abs(player.heartX + player.myX - this.heartX + this.myX)
			var playerDis2 = Math.abs(player.heartY + player.myY - this.heartY + this.myY)
			//if ladder to top/bottom side then retreat behind wall if player close on top/bottom
			if(this.ladder.pointX == 0){
				playerDisWall = Math.abs(player.heartY + player.myY - this.heartY + this.myY)
				playerDis2 = Math.abs(player.heartX + player.myX - this.heartX + this.myX)
			}
			var totPlayerDis = playerDisWall + playerDis2;
			var probRespond = totPlayerDis / this.scaredDistance;	
			if(Math.maybeSeededRandom(0,1) > probRespond){
				if(Math.maybeSeededRandom(0,1) <  playerDisWall / totPlayerDis)
					this.retreat();
				else{
					var playerDisX = (player.myX + player.heartX) - (this.myX + this.heartX);
					var playerDisY = (player.myY + player.heartY) - (this.myY + this.heartY);
					
					if(this.movX != 0 && player.movX != 0 && playerDisX > 0 != player.movX > 0)
						this.movX = -this.movX;
						
					if(this.movY != 0 && player.movY != 0 && playerDisY > 0 != player.movY > 0)
						this.movY = -this.movY;
				}
			}
			
			
		}
		
		intelligence(){	
			if(this.regainedContact){			
				this.movX = this.savedMovX;
				this.movY = this.savedMovY;
				this.awaitingContact = 0;
				this.regainedContact = false;
			}
			
			
			//////////////// Respond to player
			
			this.reactToPlayer();
				
			

			
			for(var i = 0; i < land.areas.length; i ++){
				var centX = (this.myX + this.minX) + ((this.maxX - this.minX) / 2);
				var centY = (this.myY + this.minY) + ((this.maxY - this.minY) / 2);
				
				
				if(centX >= land.areas[i].left && centX < land.areas[i].left + land.areas[i].width &&
					centY >= land.areas[i].top && centY < land.areas[i].top + land.areas[i].height){
								this.area = land.areas[i];
														
				}
			}

			
			
//			if(this.area != null){
//				if(this.movX == 1)
//					this.targetArea = this.area.rightNeighbour;
//				else if(this.movX == -1)	
//					this.targetArea = this.area.leftNeighbour;
//				else if(this.movY == -1)	
//					this.targetArea = this.area.topNeighbour;
//				else if(this.movY == 1)	
//					this.targetArea = this.area.bottomNeighbour;
//			}
					
			if(this.rotProbability != 0)
				this.rotateWithProbability();
			if(this.blockedByLandscape)
				this.respondToBlockedByLandscape();
			this.stopCounter -= 1;
			if(this.stopCounter  == 0){
				this.respondToBlockedByLandscape();
			}
				
			if(!this.adjustedRotationLast && this.rotation == 0 && this.rotProbability == 0 && isNaN(this.ladder.climbX)){  //main ladder has lost contact with wall
				if(!(this.ladder.myX + this.myX >= numPiecesX || this.ladder.myY + this.myY >= numPiecesY  || 
					this.ladder.myX + this.myX < 0 || this.ladder.myY + this.myY < 0)){
				
						this.findWall();
				}
				else{
					this.awaitingContact = 0;
				}
			}	
				
				
		}
		
		respondToBlockedByLandscape(){
			//if not currently connected to wall then do that as other ways of avoiding obstacles assume connected to wall
			if(this.awaitingContact > 0)
				this.findWall();
			else{
			
				var response = Math.maybeSeededRandom(0,1);
				if(response > retreatProb)
					this.retreat();
				else if(response > reverseProb){
					this.movX = -this.movX
					this.movY = -this.movY	
				}
				else if(response > goRoundProb){
					this.goRound();
				}
				else{
					this.stop();
				}
				
				this.blockedByLandscape = false;
				this.awaitingContact = 0;
			
			}
		}
		
		retreat(){
			this.movX = this.ladder.pointX;
			this.movY = this.ladder.pointY;
		}
		
		goRound(){
			
			var areaLeft = 1;
			var areaWidth = numPiecesX - 2;
			
			var areaTop = 1;
			var areaHeight = numPiecesY - 2;

			
			if(this.area != null){
				areaLeft = this.area.left;
				areaWidth = this.area.width;			
				areaTop = this.area.top;
				areaHeight = this.area.height;
			}
			
			
			
			if(this.movX != 0){
				
				var disAlong = ((this.ladder.myX + this.myX) - areaLeft) / areaWidth;
				
				if(disAlong < 0.4)
					disAlong -= (this.ladder.myX - this.minX) / areaWidth;
				else if(disAlong > 0.6)
					disAlong += (this.maxX - this.ladder.myX) / areaWidth;
				
				
				this.rotProbability = -disAlong;
				if(this.movX == -1)
					this.rotProbability ++;
				this.movY = -1;
				
				//if sliding along top then reverse
				if(this.ladder.myY < this.heartY){ 
					this.movY = 1;
					this.rotProbability = -this.rotProbability;

				}
				
				this.movX = 0;
			}
			else{
				//sliding along right
				var disAlong = ((this.ladder.myY + this.myY) - areaTop) / areaHeight;
				
				if(disAlong < 0.4)
					disAlong -= (this.ladder.myY - this.minY) / areaHeight;
				else if(disAlong > 0.6)
					disAlong += (this.maxY - this.ladder.myY) / areaHeight;


				this.rotProbability = disAlong;
				if(this.movY == -1)
					this.rotProbability --;
				this.movX = -1;
				
				//if sliding along top then reverse
				if(this.ladder.myX < this.heartX){ 
					this.movX = 1;
					this.rotProbability = -this.rotProbability;

				}
				
				this.movY = 0;

				
				
			}
			
			
			//don't rotate if reconnecting with wall
			if(this.awaitingContact == -1){
				this.rotProbability = 0;
			}
			
			this.rotateWithProbability();
				

		}
		
		rotateWithProbability(){
			this.rotation = Math.round(  Math.maybeSeededGaussian( this.rotProbability, 0.3)   );
			this.rotation = Math.min(Math.max(this.rotation, -2), 2);
			this.rotateAndExtract();
			this.rotProbability -= this.rotation;
			
			if(Math.abs(this.rotProbability) < 0.5)
				this.rotProbability = 0;
			
			this.adjustedRotationLast = true;
		}
		
		stop(){
			
			this.movX = 0;
			this.movY = 0;
			this.stopCounter = Math.floor(Math.maybeSeededRandom(minStopTime, maxStopTime));
		}
		
		
		wantToDamageLandscape(otherBlock){
			return(false);
	
		};
		
		respondToMove(){
			this.adjustedRotationLast = false;
		}


		ladderContacted(){
			if(this.awaitingContact > 0){
				this.regainedContact = true;
			}
		}
}

