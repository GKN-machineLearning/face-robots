Math.maybeSeededRandom = function(min, max) {
	max = max || 1;
    min = min || 0;	

	if(randsSeeded){
		return Math.seededRandomDouble(min,max);
	}
	else{
		return (Math.myRandom() * (max - min)) + min;
	}
}

Math.myRandom = function(min, max){
    max = max || 1;
    min = min || 0;	
    return (Math.random() * (max - min) + min);
	
}


//from http://indiegamr.com/generate-repeatable-random-numbers-in-js/
//Math.round() added and max and min swapped to make it easier for me to think about

//in order to work 'Math.seed' must NOT be undefined,
//so in any case, you HAVE to provide a Math.seed
Math.seededRandom = function(min, max) {
	return Math.round(Math.seededRandomDouble(min,max));
};

Math.seededRandomDouble = function(min,max){
	if(min == max)
		return min;

	 Math.seed = (Math.seed * 9301 + 49297) % 233280;
	 var rnd = Math.seed / 233280;
	 return min + rnd * (max - min);

};


//from https://stackoverflow.com/questions/25582882/javascript-math-random-normal-distribution-gaussian-bell-curve
// Standard Normal variate using Box-Muller transform.
Math.maybeSeededGaussian = function(mean=0, stdev=1) {
    const u = 1 - Math.maybeSeededRandom(); // Converting [0,1) to (0,1]
    const v = Math.maybeSeededRandom();
    const z = Math.sqrt( -2.0 * Math.log( u ) ) * Math.cos( 2.0 * Math.PI * v );
    // Transform to the desired mean and standard deviation:
    return z * stdev + mean;
}